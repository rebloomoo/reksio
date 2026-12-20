#!/usr/bin/env python3
"""writes a traced copy of bloomoodll.dll for running the original game under wine.

the copy gets small hooks in the slack at the end of .text: each one formats a line and
hands it to OutputDebugStringA (already imported), which wine prints with
WINEDEBUG=+debugstr. the export thunks (jmp rel32) are pointed at the hooks, which jump on
to the real bodies; calls inside the dll go through the same thunks, so they are seen too.
nothing else changes. lines (same text as BLOOMOO_DLLTRACE=1 in the rewrite):

  tick                     CWindow::Tick 0x100049c6 (one game pass)
  sig OBJ SIGNAL           CMC_Object::onSignal(CXString) 0x10005880, every signal raised
                           (CMC_Scene::onSignal 0x10001c71 calls it first)
  beh NAME                 CMC_Behaviour::run 0x10005f38, before its enabled check
  ent TEXT|TARGET|METHOD   CMC_Behaviour_Entry::run 0x100011c7, before its arguments run
                           (strings +0x48 / +0x5c / +0x74 of the entry)
  run OBJ^METHOD           CMC_Runner::run(CXString, ...) 0x10006b7c: a call by name (entries
                           without a method id, scene/application RUN, conditions)
  scene NAME               CMC_Scene::initialize 0x10005407
  wavend FILE              CSound4::OnWAVFinished 0x100064f1, a sound buffer's end
  gatetimeout N            the replay's input gate ran out of waits (emit_gate), N in all;
                           wine only, the run is invalid

layouts: CXString is {vptr, len +4, cap +8, char* +0xc}; CMC_Object's name is the CXString
at +0x10 (getName 0x1000137f). strings are copied by their length, at most 300 chars.

the dll must load at its preferred base 0x10000000 (the hooks use absolute addresses and add
no relocations); run_wine.sh checks it with +loaddll.

usage: patch_dll.py <bloomoodll.dll in> <out> [--events SPEC] [--fps N] [--base-scene N]
                    [--virtual-clock] [--fixed-random] [--trace-rand]
                    (never write into the original folder)

--virtual-clock: every time source runs on a clock of passes (see emit_vclock), --fps of them a
second (60, the rewrite's headless runs); --fixed-random: srand(0) at the dll's three seed points
and no counter half in CXRandom (BLOOMOO_FIXEDRANDOM=1 in the rewrite); --trace-rand: a line
"rnd XXXXXXXX" for every rand() of the dll (BLOOMOO_TRACERAND=1 in the rewrite)

usage: patch_dll.py SRC.dll DST.dll [options]
  --events STRING     replays an --events string through the dll's DirectInput reads
  --base-scene N      the replay's clock starts on the Nth scene initialize (default 0: the first pass)
  --fps N             frames of the event string per second (default 60)
  --virtual-clock     the dll's clocks run on passes
  --fixed-random      srand(0) and no counter half (the rewrite's BLOOMOO_FIXEDRANDOM=1)
  --trace-rand        a line for every rand(); needs --virtual-clock
  --trace-input       a line for input polls
  --fast              with --virtual-clock and --events: no real time wait, DirectSound modelled
                      whole and the music timer on the pass clock, the devices polled by
                      CWindow::Tick
  --end-passes N      with --fast: the dll stops for good before pass N+1
  --only KEYS         only the lines whose key is in the comma list KEYS (tick must be in it);
                      the other hooks are left out (scene still counts for --base-scene)
  -h, --help          this text

example:
  tools/winetrace/patch_dll.py copy/bloomoodll.dll.nocd copy/bloomoodll.dll --virtual-clock --fixed-random
"""
import struct
import sys

BASE = 0x10000000


class Asm:
    def __init__(self, org):
        self.org = org
        self.b = bytearray()
        self.labels = {}
        self.fix = []  # (pos, label, size)
        self.n = 0

    @property
    def here(self):
        return self.org + len(self.b)

    def raw(self, *bs):
        for x in bs:
            self.b.append(x)

    def d32(self, v):
        self.b += struct.pack('<I', v & 0xffffffff)

    def label(self, n):
        self.labels[n] = self.here

    def fresh(self):
        self.n += 1
        return 'l%d' % self.n

    def rel32(self, op, target):
        self.raw(*op)
        if isinstance(target, str):
            self.fix.append((len(self.b), target, 4))
            self.d32(0)
        else:
            self.d32(target - (self.here + 4))

    def call(self, t): self.rel32([0xE8], t)
    def jmp(self, t): self.rel32([0xE9], t)
    def jz(self, n): self.rel32([0x0F, 0x84], n)

    def align(self):
        while self.here & 15:
            self.raw(0xCC)

    def resolve(self):
        for pos, n, k in self.fix:
            if k == 'abs':
                struct.pack_into('<I', self.b, pos, self.labels[n])
            else:
                struct.pack_into('<i', self.b, pos, self.labels[n] - (self.org + pos + 4))


FRAME = 0x400  # line buffer on the stack
# offsets from esp inside a hook after pushad, pushfd and sub esp, FRAME
SAVED_ECX = FRAME + 4 + 0x18
ARG0 = FRAME + 4 + 0x20 + 4  # first stack argument of the hooked call


class Hooks:
    def __init__(self, a, ods):
        self.a = a
        self.ods = ods
        self.strings = {}

    def lit(self, s):
        a = self.a
        if s not in self.strings:
            raise KeyError(s)
        a.raw(0xBE); a.d32(self.strings[s])          # mov esi, imm32
        a.call('append')

    def ebx_saved_ecx(self):
        a = self.a
        a.raw(0x8B, 0x9C, 0x24); a.d32(SAVED_ECX)    # mov ebx, [esp+SAVED_ECX]

    def ebx_arg_ptr(self, argoff):
        a = self.a
        a.raw(0x8B, 0x9C, 0x24); a.d32(ARG0 + argoff)  # mov ebx, [esp+ARG0+argoff]

    def ebx_arg_addr(self, argoff):
        a = self.a
        a.raw(0x8D, 0x9C, 0x24); a.d32(ARG0 + argoff)  # lea ebx, [esp+ARG0+argoff]

    def cxstring_at_ebx(self, off):
        # the CXString at [ebx+off]: chars +0xc, length +4; ebx may be null
        a = self.a
        skip = a.fresh()
        a.raw(0x85, 0xDB)                            # test ebx, ebx
        a.jz(skip)
        a.raw(0x8B, 0xB3); a.d32(off + 0xc)          # mov esi, [ebx+off+0xc]
        a.raw(0x8B, 0x8B); a.d32(off + 4)            # mov ecx, [ebx+off+4]
        a.call('append_n')
        a.label(skip)

    def hex_at_ebx(self, off):
        # 8 hex digits of the dword at [ebx+off]
        a = self.a
        a.raw(0x8B, 0x83); a.d32(off)                # mov eax, [ebx+off]
        a.call('hex')

    def hex_arg(self, argoff):
        a = self.a
        a.raw(0x8B, 0x84, 0x24); a.d32(ARG0 + argoff)  # mov eax, [esp+ARG0+argoff]
        a.call('hex')

    def skip_if_cxstring_empty(self, off, label):
        a = self.a
        a.raw(0x83, 0xBB); a.d32(off + 4); a.raw(0x00)  # cmp dword [ebx+off+4], 0
        a.jz(label)

    def hook(self, img, secs, thunk, body):
        a = self.a
        tgt = thunk_target(img, secs, thunk)
        a.align()
        start = a.here
        done = a.fresh()
        a.raw(0x60, 0x9C, 0xFC)                      # pushad; pushfd; cld
        a.raw(0x81, 0xEC); a.d32(FRAME)              # sub esp, FRAME
        a.raw(0x89, 0xE7)                            # mov edi, esp
        body(self, done)
        a.raw(0xC6, 0x07, 0x00)                      # mov byte [edi], 0
        a.raw(0x89, 0xE0, 0x50)                      # mov eax, esp; push eax
        a.raw(0xFF, 0x15); a.d32(self.ods)           # call [OutputDebugStringA]
        a.label(done)
        a.raw(0x81, 0xC4); a.d32(FRAME)              # add esp, FRAME
        a.raw(0x9D, 0x61)                            # popfd; popad
        a.jmp(tgt)
        return start


def thunk_target(img, secs, va):
    o = va2off(secs, va)
    assert img[o] == 0xE9, hex(va)
    return va + 5 + struct.unpack_from('<i', img, o + 1)[0]


def va2off(secs, va):
    for n, sva, vs, ro, rs, hdr in secs:
        if sva <= va < sva + max(vs, rs):
            return ro + va - sva
    raise ValueError(hex(va))


def cstr(img, o):
    return bytes(img[o:img.index(b'\0', o)])


def find_iat(img, secs, pe, dll, fn):
    # walk the import directory for the iat slot of dll!fn
    imp = struct.unpack_from('<I', img, pe + 24 + 96 + 8)[0] + BASE
    o = va2off(secs, imp)
    while True:
        lookup, _, _, name, iat = struct.unpack_from('<IIIII', img, o)
        if not lookup and not iat:
            break
        if cstr(img, va2off(secs, BASE + name)).lower() == dll.lower():
            i = 0
            while True:
                th = struct.unpack_from('<I', img, va2off(secs, BASE + lookup) + 4 * i)[0]
                if not th:
                    break
                if isinstance(fn, int):  # by ordinal
                    if th & 0x80000000 and th & 0xffff == fn:
                        return BASE + iat + 4 * i
                elif not th & 0x80000000 and cstr(img, va2off(secs, BASE + th) + 2) == fn:
                    return BASE + iat + 4 * i
                i += 1
        o += 20
    raise KeyError(fn)


VCLOCK = False  # --virtual-clock: the tick hook moves the virtual clock on first


def body_tick(h, done):
    if VCLOCK:
        h.a.raw(0x57)                                # push edi (the line)
        h.a.call('vtick')
        h.a.raw(0x5F)                                # pop edi
    h.lit('tick')


def body_sig(h, done):
    # ecx object, arg0 the CXString signal
    h.lit('sig ')
    h.ebx_saved_ecx(); h.cxstring_at_ebx(0x10)
    h.lit(' ')
    h.ebx_arg_addr(0); h.cxstring_at_ebx(0)


def body_beh(h, done):
    h.lit('beh ')
    h.ebx_saved_ecx(); h.cxstring_at_ebx(0x10)


def body_ent(h, done):
    h.lit('ent ')
    h.ebx_saved_ecx()
    h.cxstring_at_ebx(0x48)
    h.lit('|')
    h.cxstring_at_ebx(0x5c)
    h.lit('|')
    h.cxstring_at_ebx(0x74)


def body_run(h, done):
    # arg0 CXString method, arg +0x10 the object
    h.lit('run ')
    h.ebx_arg_ptr(0x10); h.cxstring_at_ebx(0x10)
    h.lit('^')
    h.ebx_arg_addr(0); h.cxstring_at_ebx(0)


SCENES_VAR = None  # count of CMC_Scene::initialize calls, for the replay's time base


def body_scene(h, done):
    h.a.raw(0xFF, 0x05); h.a.d32(SCENES_VAR)      # inc dword [scenes]
    h.lit('scene ')
    h.ebx_saved_ecx(); h.cxstring_at_ebx(0x10)


def body_wavend(h, done):
    # CSound4::OnWAVFinished 0x100064f1 (vtable +0xd4, called by CSoundManager::domodal
    # 0x10003f08 once IsPlaying says the buffer stopped): the file, the CXString at +4
    # (SetFileName 0x10001b5e). BLOOMOO_SOUNDENDS ends the rewrite's player of that file there
    h.lit('wavend ')
    h.ebx_saved_ecx(); h.cxstring_at_ebx(4)


def body_itick(h, done):  # diagnostic (--trace-input): CDXMouse::tick 0x10001b59 / CKeyboard 0x10001438
    h.lit('itick')


def body_aplay(h, done):  # diagnostic, add to HOOKS when needed: "aplay FILE EV STATE FLAGS CUREV"
    # CAnimo::Play(event, frame, fps): the file (+0x15c), the event, +0x238 (0 playing), the
    # flags +0x224 and the current event (+0x220)
    h.lit('aplay ')
    h.ebx_saved_ecx(); h.cxstring_at_ebx(0x15c)
    h.lit(' '); h.hex_arg(0)
    h.lit(' '); h.hex_at_ebx(0x238)
    h.lit(' '); h.hex_at_ebx(0x224)
    h.lit(' '); h.hex_at_ebx(0x220)


# the addresses here and in the comments are RiKN's. a game's own come from resolve_sites():
# thunks by their export name, the call sites by their code bytes (each must match only once)
def body_apos(h, done):  # diagnostic (--trace-apos): CAnimo::SetEventFrame(int, int) before its body
    # "apos EV FRAME X Y" with +0x7c, +0x80. BLOOMOO_TRACEAPOS=1 prints the same in the rewrite
    h.lit('apos ')
    h.ebx_saved_ecx()
    h.hex_arg(0); h.lit(' '); h.hex_arg(4); h.lit(' ')
    h.hex_at_ebx(0x7c); h.lit(' '); h.hex_at_ebx(0x80)
    h.lit(' '); h.hex_at_ebx(0x230); h.lit(' '); h.hex_at_ebx(0x234)


HOOK_EXPORTS = [
    ('?Tick@CWindow@BlooMooDLL@@QAEHXZ', body_tick),
    ('?onSignal@CMC_Object@BlooMooDLL@@UAE_NVCXString@2@@Z', body_sig),
    ('?run@CMC_Behaviour@BlooMooDLL@@UAE_NPAVCMC_Object@2@PAVCXArray@2@_N@Z', body_beh),
    ('?run@CMC_Behaviour_Entry@BlooMooDLL@@QAEPAVCMC_Variable@2@PAVCMC_Object@2@PAVCXArray@2@@Z', body_ent),
    ('?run@CMC_Runner@BlooMooDLL@@UAEPAVCMC_Variable@2@VCXString@2@PAVCMC_Object@2@PAVCMC_ObjectsContainer@2@PAVCXVector@2@@Z', body_run),
    ('?initialize@CMC_Scene@BlooMooDLL@@UAE_NPAV12@@Z', body_scene),
    ('?OnWAVFinished@CSound4@BlooMooDLL@@UAEXXZ', body_wavend),
]
HOOKS = []
# the line key of each hook body, for --only
HOOK_KEYS = {body_tick: 'tick', body_sig: 'sig', body_beh: 'beh', body_ent: 'ent', body_run: 'run',
             body_scene: 'scene', body_wavend: 'wavend', body_apos: 'apos', body_itick: 'itick'}


def body_scene_count(h, done):
    # --only without scene: the count the replay's base scene needs, no line
    h.a.raw(0xFF, 0x05); h.a.d32(SCENES_VAR)      # inc dword [scenes]
    h.a.jmp(done)


APOS_EXPORT = '?SetEventFrame@CAnimo@BlooMooDLL@@QAEXHH@Z'
INPUT_EXPORTS = ['?tick@CDXMouse@BlooMooDLL@@UAEXXZ', '?tick@CKeyboard@BlooMooDLL@@UAEXXZ']
STRINGS = ['gatetimeout ', 'apos ', 'itick', 'wavend ', 'rnd ', 'aplay ', 'tick', 'sig ', 'beh ', 'ent ', 'run ', 'scene ', ' ', '^', '|']


SEC_SIZE = 0x40000  # the new section: hooks, strings, the replay tables and their state

# call sites inside the dll the replay takes over (Ghidra listing of the bodies):
# CDXMouse::tick 0x10001b59 (body 0x100d42b0): GetDeviceData through the device vtable +0x28,
#   100d42e8 MOV EDX,[EAX] / MOV EDX,[EDX+0x28] / PUSH 0x14 / PUSH EAX / CALL EDX (10 bytes);
#   100d451e CALL [GetCursorPos], 100d4530 CALL [ScreenToClient] (6 bytes each)
# CKeyboard tick 0x10001438 (body 0x100d4f00): 100d4f54 MOV ECX,[EAX] / PUSH 0x14 / PUSH EAX /
#   MOV EAX,[ECX+0x28] / CALL EAX (10 bytes)
MOUSE_CODE = bytes([0x8B, 0x10, 0x8B, 0x52, 0x28, 0x6A, 0x14, 0x50, 0xFF, 0xD2])
KEYB_CODE = bytes([0x8B, 0x08, 0x6A, 0x14, 0x50, 0x8B, 0x41, 0x28, 0xFF, 0xD0])
MOUSE_GDD = KEYB_GDD = CURSOR_CALL = S2C_CALL = None  # resolve_sites
# the game's timer: CHiResTimer::GetTickCount 0x1000546b on the object at 0x10232a58, as the
# keyboard tick itself calls it (100d4f5e)
TIMER_OBJ = TIMER_FN = None  # resolve_sites


def parse_events(spec, fps):
    """our --events string -> (mouse, keys) lists of (ms, kind, a, b); kind 1 move, 2 down,
    3 up, 4 key down, 5 key up. a frame is 1000 / fps ms of game time"""
    mouse, keys = [], []
    for e in spec.split(';'):
        e = e.strip()
        if not e:
            continue
        parts = e.split(':')
        f = int(parts[0])
        what = parts[1]
        arg = parts[2] if len(parts) > 2 else ''
        ms = f * 1000 // fps
        if what == 'move':
            x, y = (int(v) for v in arg.split(','))
            mouse.append((ms, 1, x, y))
        elif what == 'down':
            mouse.append((ms, 2, 0, 0))
        elif what == 'up':
            mouse.append((ms, 3, 0, 0))
        elif what == 'key':
            keys.append((ms, 4, int(arg), 0))
        elif what == 'keyup':
            keys.append((ms, 5, int(arg), 0))
        else:
            raise SystemExit('replay does not know "%s" (move, down, up, key, keyup only)' % what)
    return sorted(mouse, key=lambda t: t[0]), sorted(keys, key=lambda t: t[0])


def jcc(a, op2, label):
    a.raw(0x0F, op2)
    a.fix.append((len(a.b), label, 4))
    a.d32(0)


def emit_replay(a, mouse, keys, base_scene, fixed_base=0):
    """GetDeviceData stand-ins for the mouse and the keyboard, and GetCursorPos /
    ScreenToClient for the mouse tick; the real devices are never read, so the host's mouse
    and keys do not reach the game. time is the game timer minus its value at the first poll"""
    var = {}
    for n in ('base', 'curx', 'cury', 'mi', 'ki'):
        var[n] = a.here
        # with the virtual clock the base is the clock's start, so frame F of the events is
        # pass F, as in the rewrite (fixed_base, never 0)
        a.d32(fixed_base if n == 'base' else 0)
    a.align()
    tabs = {}
    for name, t in (('mt', mouse), ('kt', keys)):
        tabs[name] = a.here
        for ms, kind, x, y in t:
            a.d32(ms); a.d32(kind); a.d32(x); a.d32(y)
        a.d32(0xffffffff); a.d32(0); a.d32(0); a.d32(0)  # end: never due
    a.align()

    # now: eax = game ms since the time base (ecx, edx clobbered). the base is the first poll
    # once base_scene scene initializes have begun (0: the very first poll); until then 0
    a.label('now')
    a.raw(0xB9); a.d32(TIMER_OBJ)                    # mov ecx, timer object
    a.call(TIMER_FN)
    a.raw(0x8B, 0x0D); a.d32(var['base'])            # mov ecx, [base]
    a.raw(0x85, 0xC9)                                # test ecx, ecx
    nz, notyet = a.fresh(), a.fresh()
    jcc(a, 0x85, nz)                                 # jnz nz
    a.raw(0x81, 0x3D); a.d32(SCENES_VAR); a.d32(base_scene)  # cmp dword [scenes], base_scene
    jcc(a, 0x82, notyet)                             # jb notyet
    a.raw(0x89, 0xC1, 0x83, 0xC9, 0x01)              # mov ecx, eax; or ecx, 1
    a.raw(0x89, 0x0D); a.d32(var['base'])            # mov [base], ecx
    a.label(nz)
    # the mouse and the keyboard poll on different threads: one can read the timer just before
    # the other set the base, so a negative difference is 0
    a.raw(0x29, 0xC8, 0x79, 0x02, 0x31, 0xC0, 0xC3)  # sub eax, ecx; jns +2; xor eax, eax; ret
    a.label(notyet)
    a.raw(0x31, 0xC0, 0xC3)                          # xor eax, eax; ret

    def gdd(label, table, index, mouse_side):
        # stdcall (device, cbObjectData, rgdod, pdwInOut, dwFlags) -> 0 (DI_OK)
        a.align()
        a.label(label)
        if POLLS:
            # counted before the clock is read (the virtual clock's input gate); a call turns
            # the gate on again after a wait that ran out
            a.raw(0xF0, 0xFF, 0x05); a.d32(POLLS['m' if mouse_side else 'k'])  # lock inc [polls]
            a.raw(0xC6, 0x05); a.d32(POLLS['gateoff']); a.raw(0x00)           # mov byte [gateoff], 0
        a.raw(0x53, 0x56, 0x57, 0x55)                # push ebx, esi, edi, ebp
        a.raw(0x8B, 0x7C, 0x24, 0x1C)                # mov edi, [esp+0x1c] rgdod
        a.raw(0x8B, 0x74, 0x24, 0x20)                # mov esi, [esp+0x20] pdwInOut
        a.call('now')
        a.raw(0x89, 0xC5)                            # mov ebp, eax (now)
        a.raw(0x8B, 0x1D); a.d32(index)              # mov ebx, [index]
        a.raw(0x31, 0xC9)                            # xor ecx, ecx (count)
        top, done, notmove, rec = a.fresh(), a.fresh(), a.fresh(), a.fresh()
        a.label(top)
        a.raw(0x3B, 0x0E)                            # cmp ecx, [esi] (capacity)
        jcc(a, 0x83, done)                           # jae done
        a.raw(0x89, 0xD8, 0xC1, 0xE0, 0x04)          # mov eax, ebx; shl eax, 4
        a.raw(0x05); a.d32(table)                    # add eax, table
        a.raw(0x39, 0x28)                            # cmp [eax], ebp
        jcc(a, 0x87, done)                           # ja done (not due yet)
        a.raw(0x8B, 0x50, 0x04)                      # mov edx, [eax+4] kind
        a.raw(0x85, 0xD2)                            # test edx, edx (the end record)
        jcc(a, 0x84, done)                           # jz done
        if mouse_side:
            a.raw(0x83, 0xFA, 0x01)                  # cmp edx, 1
            jcc(a, 0x85, notmove)
            a.raw(0x8B, 0x50, 0x08, 0x89, 0x15); a.d32(var['curx'])  # curx = [eax+8]
            a.raw(0x8B, 0x50, 0x0C, 0x89, 0x15); a.d32(var['cury'])  # cury = [eax+12]
            a.raw(0xC7, 0x07); a.d32(0)              # dwOfs = DIMOFS_X
            a.raw(0xC7, 0x47, 0x04); a.d32(0)        # dwData
            a.jmp(rec)
            a.label(notmove)
            a.raw(0xC7, 0x07); a.d32(0x0C)           # dwOfs = DIMOFS_BUTTON0
            a.raw(0x83, 0xFA, 0x02, 0x0F, 0x94, 0xC2)  # cmp edx, 2; sete dl
            a.raw(0x0F, 0xB6, 0xD2, 0xC1, 0xE2, 0x07)  # movzx edx, dl; shl edx, 7 (0x80 down)
            a.raw(0x89, 0x57, 0x04)                  # mov [edi+4], edx
        else:
            a.raw(0x83, 0xFA, 0x04, 0x0F, 0x94, 0xC2)  # cmp edx, 4; sete dl
            a.raw(0x0F, 0xB6, 0xD2, 0xC1, 0xE2, 0x07)  # movzx edx, dl; shl edx, 7
            a.raw(0x89, 0x57, 0x04)                  # dwData
            a.raw(0x8B, 0x50, 0x08, 0x89, 0x17)      # dwOfs = the DIK code
        a.label(rec)
        a.raw(0xC7, 0x47, 0x08); a.d32(0)            # dwTimeStamp
        a.raw(0xC7, 0x47, 0x0C); a.d32(0)            # dwSequence
        a.raw(0xC7, 0x47, 0x10); a.d32(0)            # uAppData
        a.raw(0x83, 0xC7, 0x14, 0x41, 0x43)          # add edi, 0x14; inc ecx; inc ebx
        a.jmp(top)
        a.label(done)
        a.raw(0x89, 0x1D); a.d32(index)              # mov [index], ebx
        a.raw(0x89, 0x0E)                            # mov [esi], ecx
        a.raw(0x31, 0xC0)                            # xor eax, eax
        a.raw(0x5D, 0x5F, 0x5E, 0x5B)                # pop ebp, edi, esi, ebx
        a.raw(0xC2, 0x14, 0x00)                      # ret 0x14

    gdd('gdd_mouse', tabs['mt'], var['mi'], True)
    gdd('gdd_keyb', tabs['kt'], var['ki'], False)
    # GetCursorPos(LPPOINT): the replayed position, already in client coordinates
    a.align()
    a.label('cursorpos')
    a.raw(0x8B, 0x44, 0x24, 0x04)                    # mov eax, [esp+4]
    a.raw(0x8B, 0x0D); a.d32(var['curx']); a.raw(0x89, 0x08)        # [eax] = curx
    a.raw(0x8B, 0x0D); a.d32(var['cury']); a.raw(0x89, 0x48, 0x04)  # [eax+4] = cury
    a.raw(0xB8); a.d32(1); a.raw(0xC2, 0x04, 0x00)   # return 1, ret 4
    # ScreenToClient(hwnd, LPPOINT): nothing to do
    a.align()
    a.label('s2c')
    a.raw(0xB8); a.d32(1); a.raw(0xC2, 0x08, 0x00)


# the virtual clock (--virtual-clock). every time source the dll reads goes through its import
# table: KERNEL32 GetTickCount (CXTimer domodal 0x101005b0, the CWindow seed 0x1010283d, ...),
# QueryPerformanceCounter / QueryPerformanceFrequency (CHiResTimer::GetTickCount 0x1000546b,
# Tick 0x10002f18, Init 0x10006749: the animation and replay clock), WINMM timeGetTime
# (SYSTEM GETSYSTEMTIME 0x100026d5 / 0x10006721). the loader fills the slots before the entry
# point runs, so a stub in front of the entry point (DllMain) keeps the real pointers and puts
# stand-ins in the slots (.idata is writable). the clock is ms = VBASE + ceil(pass * 1000 / fps),
# pass the CWindow::Tick calls before this one: the rewrite's headless clock (1000, then 17, 17,
# 16 ms a frame). QueryPerformanceFrequency is 1e9 and a counter read is that ms in ns plus one
# per read since the pass began (a busy wait on the counter, 0x10092540, still ends; the ms do not
# move). each pass also waits in real time for its 1/fps share (real counter and Sleep), so the
# sounds, which play in real time, end on about the same pass as in the rewrite. a late pass is
# caught up by the next ones (60 passes still take a second); more than LAG shares late (a scene
# load) starts the schedule again instead
LAG = 15
VBASE = 1000
TIME_IMPORTS = [(b'KERNEL32.dll', b'GetTickCount', 'v_ms'), (b'WINMM.dll', b'timeGetTime', 'v_ms'),
                (b'KERNEL32.dll', b'QueryPerformanceCounter', 'v_qpc'),
                (b'KERNEL32.dll', b'QueryPerformanceFrequency', 'v_qpf')]


POLLS = {}  # the replay's poll counters (emit_vclock makes them, emit_replay's stubs count)


GATE_WAITS = 5000   # Sleep(1) waits for a pass's input polls once the input thread has polled
FIRST_WAITS = 100   # the same before both devices ever polled (no input thread yet)


def emit_gate(a, var, h):
    """the replayed input, pass exact: the dll's mouse and keyboard ticks (CDXMouse::tick
    0x10001b59, CKeyboard 0x10001438) run on an input thread of their own, a few times a pass,
    so an event due on pass N reached the game on N or N+1 by thread timing. the pass waits
    here, after the clock moved, until both stubs have been called again (they count with a
    locked inc before they read the clock), so whatever is due on N is handed over before the
    pass runs. before both devices have polled once (no input thread yet) at most FIRST_WAITS
    waits of Sleep(1), a tenth of a second, uncounted. after that GATE_WAITS: a wait that runs
    out there means the events reached the game whenever the thread next ran, so the run is not
    pass exact. it counts in [gatetimeouts] and writes "gatetimeout N" (the count, 8 hex
    digits) before that pass's tick line; physcmp.py fails such a run. a dead thread costs the
    long wait once: the gate stays off until a stub runs again"""
    skip_g, loop_g, wait_g, first_g = a.fresh(), a.fresh(), a.fresh(), a.fresh()
    a.raw(0xA1); a.d32(var['vms'])                   # mov eax, [vms]
    a.raw(0x87, 0x05); a.d32(var['vms'])             # xchg [vms], eax (a full barrier)
    a.raw(0x80, 0x3D); a.d32(var['gateoff']); a.raw(0x00)  # cmp byte [gateoff], 0
    jcc(a, 0x85, skip_g)
    a.raw(0x8B, 0x1D); a.d32(var['mpolls'])          # mov ebx, [mpolls]
    a.raw(0x8B, 0x2D); a.d32(var['kpolls'])          # mov ebp, [kpolls]
    a.raw(0xB9); a.d32(GATE_WAITS)                   # mov ecx, GATE_WAITS
    a.raw(0x85, 0xDB)                                # test ebx, ebx
    jcc(a, 0x84, first_g)                            # jz: the mouse never polled
    a.raw(0x85, 0xED)                                # test ebp, ebp
    jcc(a, 0x85, loop_g)                             # jnz: both have polled
    a.label(first_g)
    a.raw(0xB9); a.d32(FIRST_WAITS)                  # mov ecx, FIRST_WAITS
    a.label(loop_g)
    a.raw(0x39, 0x1D); a.d32(var['mpolls'])          # cmp [mpolls], ebx
    jcc(a, 0x84, wait_g)
    a.raw(0x39, 0x2D); a.d32(var['kpolls'])          # cmp [kpolls], ebp
    jcc(a, 0x85, skip_g)
    a.label(wait_g)
    a.raw(0x51, 0x6A, 0x01)                          # push ecx; push 1
    a.raw(0xFF, 0x15); a.d32(var['realsleep'])       # call [realsleep]
    a.raw(0x59, 0x49)                                # pop ecx; dec ecx
    jcc(a, 0x85, loop_g)                             # jnz loop
    # no poll in time: stop waiting until a stub runs again
    a.raw(0xC6, 0x05); a.d32(var['gateoff']); a.raw(0x01)
    a.raw(0x85, 0xDB)                                # test ebx, ebx
    jcc(a, 0x84, skip_g)                             # the first waits are not counted
    a.raw(0x85, 0xED)                                # test ebp, ebp
    jcc(a, 0x84, skip_g)
    a.raw(0xFF, 0x05); a.d32(var['gatetimeouts'])    # inc dword [gatetimeouts]
    a.raw(0x83, 0xEC, 0x20, 0x89, 0xE7)              # sub esp, 0x20; mov edi, esp
    h.lit('gatetimeout ')
    a.raw(0xA1); a.d32(var['gatetimeouts'])          # mov eax, [gatetimeouts]
    a.call('hex')
    a.raw(0xC6, 0x07, 0x00)                          # mov byte [edi], 0
    a.raw(0x89, 0xE0, 0x50)                          # mov eax, esp; push eax
    a.raw(0xFF, 0x15); a.d32(h.ods)                  # call [OutputDebugStringA]
    a.raw(0x83, 0xC4, 0x20)                          # add esp, 0x20
    a.label(skip_g)


FAST = False       # --fast: no real time wait, the multimedia timers stepped on the pass clock
END_PASSES = 0     # --end-passes N (with --fast): the main thread holds before pass N+1
TIMERS = 16        # timeSetEvent slots of the stand-in
TIMER_SIZE = 24    # active, id, delay, cb, user, next (each a dword)
FAST_IMPORTS = [(b'WINMM.dll', b'timeSetEvent', 'v_tse'), (b'WINMM.dll', b'timeKillEvent', 'v_tke'),
                (b'WINMM.dll', b'timeBeginPeriod', 'v_tbp'), (b'WINMM.dll', b'timeEndPeriod', 'v_tbp')]
POST_DOMODAL = '?domodal@CSoundManager@BlooMooDLL@@QAEXXZ'
DSC_SLOT = GALLOC_SLOT = GFREE_SLOT = ODS_SLOT = None  # main: DirectSoundCreate8's, GlobalAlloc's,
# GlobalFree's and OutputDebugStringA's iat slots


def emit_fast(a, var):
    """--fast: the multimedia timers on the pass clock. timeSetEvent keeps the callback in a
    table and starts no thread; the due ones run right after CSoundManager::domodal (the pass's
    sounds), each with [atime] at its own due time (the rewrite's MusicStream::poll, which
    catches a stalled pass up period by period), oldest due first. the callback runs on the
    main thread, so whatever it reads (the stream's play cursor) is pass exact"""
    var['timers'] = a.here
    a.b += bytes(TIMERS * TIMER_SIZE)
    for n in ('tseq',):
        var[n] = a.here
        a.d32(0)
    T = var['timers']
    # timeSetEvent(delay, resolution, cb, user, flags) -> id, stdcall
    a.align()
    a.label('v_tse')
    full, scan, found = a.fresh(), a.fresh(), a.fresh()
    a.raw(0x31, 0xC9)                                # xor ecx, ecx
    a.label(scan)
    a.raw(0x83, 0xB9); a.d32(T); a.raw(0x00)         # cmp dword [T+ecx], 0
    jcc(a, 0x84, found)
    a.raw(0x83, 0xC1, TIMER_SIZE)                    # add ecx, TIMER_SIZE
    a.raw(0x81, 0xF9); a.d32(TIMERS * TIMER_SIZE)    # cmp ecx, end
    jcc(a, 0x82, scan)                               # jb scan
    a.raw(0x31, 0xC0, 0xC2, 0x14, 0x00)              # no slot: return 0 (a failed timeSetEvent)
    a.label(found)
    a.raw(0x8B, 0x44, 0x24, 0x14)                    # mov eax, [esp+0x14] flags
    a.raw(0x83, 0xE0, 0x01, 0x40)                    # and eax, 1 (TIME_PERIODIC); inc eax: 1 once, 2 periodic
    a.raw(0x89, 0x81); a.d32(T)                      # mov [T+ecx], eax (active)
    a.raw(0xFF, 0x05); a.d32(var['tseq'])            # inc dword [tseq]
    a.raw(0xA1); a.d32(var['tseq'])                  # mov eax, [tseq] (ids are never 0)
    a.raw(0x89, 0x81); a.d32(T + 4)                  # mov [T+4+ecx], eax (id)
    a.raw(0x8B, 0x54, 0x24, 0x04)                    # mov edx, [esp+4] delay
    a.raw(0x89, 0x91); a.d32(T + 8)
    a.raw(0x03, 0x15); a.d32(var['atime'])           # add edx, [atime]
    a.raw(0x89, 0x91); a.d32(T + 20)                 # next = atime + delay
    a.raw(0x8B, 0x54, 0x24, 0x0C)                    # mov edx, [esp+0xc] cb
    a.raw(0x89, 0x91); a.d32(T + 12)
    a.raw(0x8B, 0x54, 0x24, 0x10)                    # mov edx, [esp+0x10] user
    a.raw(0x89, 0x91); a.d32(T + 16)
    a.raw(0xC2, 0x14, 0x00)                          # ret 0x14
    # timeKillEvent(id) -> 0, or MMSYSERR_INVALPARAM (11) for an id not running
    a.align()
    a.label('v_tke')
    scan2, hit = a.fresh(), a.fresh()
    a.raw(0x8B, 0x44, 0x24, 0x04)                    # mov eax, [esp+4]
    a.raw(0x31, 0xC9)                                # xor ecx, ecx
    a.label(scan2)
    a.raw(0x83, 0xB9); a.d32(T); a.raw(0x00)         # cmp dword [T+ecx], 0
    nxt = a.fresh()
    jcc(a, 0x84, nxt)
    a.raw(0x39, 0x81); a.d32(T + 4)                  # cmp [T+4+ecx], eax
    jcc(a, 0x84, hit)
    a.label(nxt)
    a.raw(0x83, 0xC1, TIMER_SIZE)
    a.raw(0x81, 0xF9); a.d32(TIMERS * TIMER_SIZE)
    jcc(a, 0x82, scan2)
    a.raw(0xB8); a.d32(11); a.raw(0xC2, 0x04, 0x00)
    a.label(hit)
    a.raw(0xC7, 0x81); a.d32(T); a.d32(0)            # mov dword [T+ecx], 0
    a.raw(0x31, 0xC0, 0xC2, 0x04, 0x00)
    # timeBeginPeriod / timeEndPeriod(period) -> TIMERR_NOERROR
    a.align()
    a.label('v_tbp')
    a.raw(0x31, 0xC0, 0xC2, 0x04, 0x00)

    # vtimers: every timer due by [vms], the oldest first; registers kept
    a.align()
    a.label('vtimers')
    top, best, skip, fire, done = a.fresh(), a.fresh(), a.fresh(), a.fresh(), a.fresh()
    a.raw(0x60)                                      # pushad
    a.label(top)
    a.raw(0xBF, 0xFF, 0xFF, 0xFF, 0xFF)              # mov edi, -1 (no due timer yet)
    a.raw(0x31, 0xC9)                                # xor ecx, ecx
    a.label(best)
    a.raw(0x83, 0xB9); a.d32(T); a.raw(0x00)         # cmp dword [T+ecx], 0
    jcc(a, 0x84, skip)
    a.raw(0xA1); a.d32(var['vms'])                   # mov eax, [vms]
    a.raw(0x2B, 0x81); a.d32(T + 20)                 # sub eax, [next]
    jcc(a, 0x88, skip)                               # js: not due
    a.raw(0x83, 0xFF, 0xFF)                          # cmp edi, -1
    take = a.fresh()
    jcc(a, 0x84, take)
    a.raw(0x8B, 0x81); a.d32(T + 20)                 # mov eax, [next]
    a.raw(0x2B, 0x87); a.d32(T + 20)                 # sub eax, [T+20+edi]
    jcc(a, 0x89, skip)                               # jns: not older than the one taken
    a.label(take)
    a.raw(0x89, 0xCF)                                # mov edi, ecx
    a.label(skip)
    a.raw(0x83, 0xC1, TIMER_SIZE)
    a.raw(0x81, 0xF9); a.d32(TIMERS * TIMER_SIZE)
    jcc(a, 0x82, best)
    a.raw(0x83, 0xFF, 0xFF)                          # cmp edi, -1
    jcc(a, 0x84, done)
    a.label(fire)
    a.raw(0x8B, 0x87); a.d32(T + 20)                 # mov eax, [next]
    a.raw(0xA3); a.d32(var['atime'])                 # the callback's time is its due time
    a.raw(0x83, 0xBF); a.d32(T); a.raw(0x01)         # cmp dword [T+edi], 1 (a one shot)
    once, called = a.fresh(), a.fresh()
    jcc(a, 0x84, once)
    a.raw(0x8B, 0x97); a.d32(T + 8)                  # mov edx, [delay]
    a.raw(0x01, 0x97); a.d32(T + 20)                 # add [next], edx
    a.jmp(called)
    a.label(once)
    a.raw(0xC7, 0x87); a.d32(T); a.d32(0)            # mov dword [T+edi], 0
    a.label(called)
    a.raw(0x89, 0xE6)                                # mov esi, esp (stdcall or cdecl alike)
    a.raw(0x6A, 0x00, 0x6A, 0x00)                    # push 0 (dw2); push 0 (dw1)
    a.raw(0xFF, 0xB7); a.d32(T + 16)                 # push [user]
    a.raw(0x6A, 0x00)                                # push 0 (msg)
    a.raw(0xFF, 0xB7); a.d32(T + 4)                  # push [id]
    a.raw(0xFF, 0x97); a.d32(T + 12)                 # call [cb]
    a.raw(0x89, 0xF4)                                # mov esp, esi
    a.jmp(top)
    a.label(done)
    a.raw(0xA1); a.d32(var['vms'])
    a.raw(0xA3); a.d32(var['atime'])
    a.raw(0x61, 0xC3)                                # popad; ret

    # CWindow::Tick's call of CSoundManager::domodal comes here (ecx kept): domodal, then the
    # due timers. its other caller (0x100eedb4 in RiKwA) is left alone
    a.align()
    a.label('dm_post')
    a.call('dm_thunk')
    a.call('vtimers')
    a.raw(0xC3)


# --fast: DirectSound modelled whole, on the pass clock, with no call into wine's dsound (which
# still loads: DSOUND.dll's only import is ordinal 11, DirectSoundCreate8, called once,
# 0x1010416c's thunk from 0x100ed80a in RiKwA). what the dll does with it (RiKwA, read with REA's
# ghidra): on the device SetCooperativeLevel(hwnd, 2)
# (0x100ed82e), CreateSoundBuffer and Release
# (DestroySoundBuffer 0x100ed9d0); the primary buffer (0x100ed850) is made with flags 0xe1 and no
# format, then SetFormat, then QueryInterface for IDirectSoundBuffer8 into 0x1024b938, which
# 0x100ed94c overwrites with the primary itself (wine answers E_NOINTERFACE there). a CSound4
# buffer has flags 0x100e0 and the WAV's data size (load 0x100edeeb), the stream's ring 0xe0 and
# nAvgBytesPerSec * 1200 / 1000 bytes (0x100eefd4). on those: Release, GetCurrentPosition,
# GetVolume (the stream's getVolume), GetStatus, Lock and Unlock (flags always 0), Play, Stop,
# SetCurrentPosition, SetFormat (the stream, after its setup 0x100ed68f: wine says DSERR_INVALIDCALL
# for a secondary buffer), SetVolume, SetPan, SetFrequency and Restore (the stream's TimeFunc
# 0x100ecc44, only for DSBSTATUS_BUFFERLOST, which the model never reports).
# the model: GlobalAlloc'd objects {vtable, refs, the buffer's state}, freed by the last Release;
# a secondary buffer's memory is its own GlobalAlloc of the description's size, handed out by Lock.
# the play cursor is pos0 + (atime - t0) * rate / 1000 frames, wrapped when looping, held at the
# end when not; a buffer that is not looping stops once it is there. volume, pan and frequency are
# range checked as dsound does (-10000..0, -10000..10000, 0 or 100..200000) and kept. any other
# method writes "vdsound unknown IFACE K" and holds the main thread for good: the run ends short
# and physcmp fails it
DSC8_ORDINAL = 11
DS_METHODS = 12    # IDirectSound8
DSB_METHODS = 24   # IDirectSoundBuffer8
PROXY_SIZE = 64
P_REFS, P_FRAMES, P_ALIGN, P_RATE, P_ORIG, P_PLAY, P_LOOP, P_POS0, P_T0 = 4, 8, 12, 16, 20, 24, 28, 32, 36
P_BYTES, P_MEM, P_VOL, P_PAN, P_PRIM = 40, 44, 48, 52, 56
DS_OK, E_NOINTERFACE, E_OUTOFMEMORY, DSERR_INVALIDPARAM, DSERR_INVALIDCALL = 0, 0x80004002, 0x8007000E, 0x80070057, 0x88780032
DS_USED = (1, 2, 3, 6)
DSP_USED = (0, 1, 2, 14)
DSB_USED = (1, 2, 4, 6, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20)


def emit_dsound(a, var, galloc, gfree, ods):
    """galloc, gfree: GlobalAlloc's and GlobalFree's slots; ods OutputDebugStringA's; var['realsleep']
    the real Sleep, for holding after an unknown method"""
    a.align()
    tables = {}
    for name, n in (('ds', DS_METHODS), ('dsp', DSB_METHODS), ('dsb', DSB_METHODS)):
        tables[name] = a.here
        for k in range(n):
            a.fix.append((len(a.b), '%s_%d' % (name, k), 'abs')); a.d32(0)
    var['dsvtbl'], var['dspvtbl'], var['dsbvtbl'] = tables['ds'], tables['dsp'], tables['dsb']
    texts = {}
    for name, n, used in (('ds', DS_METHODS, DS_USED), ('dsp', DSB_METHODS, DSP_USED), ('dsb', DSB_METHODS, DSB_USED)):
        for k in range(n):
            if k not in used:
                texts[name, k] = a.here
                a.b += b'vdsound unknown %s %02d\0' % (name.encode(), k)

    # any other method: its line, then the main thread holds
    for (name, k), text in texts.items():
        a.align()
        a.label('%s_%d' % (name, k))
        hold = a.fresh()
        a.raw(0x68); a.d32(text)                     # push the line
        a.raw(0xFF, 0x15); a.d32(ods)                # call [OutputDebugStringA]
        a.label(hold)
        a.raw(0x6A, 0xFF)                            # push INFINITE
        a.raw(0xFF, 0x15); a.d32(var['realsleep'])
        a.jmp(hold)

    # vds_new: eax a vtable -> eax a new object of it with one reference, or 0 (ecx, edx lost)
    a.align()
    a.label('vds_new')
    nul = a.fresh()
    a.raw(0x50)                                      # push eax
    a.raw(0x6A, PROXY_SIZE, 0x6A, 0x40)              # push PROXY_SIZE; push GMEM_ZEROINIT
    a.raw(0xFF, 0x15); a.d32(galloc)                 # call [GlobalAlloc]
    a.raw(0x59)                                      # pop ecx (the vtable)
    a.raw(0x85, 0xC0); jcc(a, 0x84, nul)
    a.raw(0x89, 0x08)                                # mov [eax], ecx
    a.raw(0xC7, 0x40, P_REFS); a.d32(1)
    a.label(nul)
    a.raw(0xC3)

    # DirectSoundCreate8(guid, ppDS, outer)
    a.align()
    a.label('v_dsc8')
    oom = a.fresh()
    a.raw(0xB8); a.d32(tables['ds'])                 # mov eax, the device's vtable
    a.call('vds_new')
    a.raw(0x85, 0xC0); jcc(a, 0x84, oom)
    a.raw(0x8B, 0x4C, 0x24, 0x08, 0x89, 0x01)        # mov ecx, [esp+8] ppDS; mov [ecx], eax
    a.raw(0x31, 0xC0, 0xC2, 0x0C, 0x00)              # DS_OK; ret 0xc
    a.label(oom)
    a.raw(0xB8); a.d32(E_OUTOFMEMORY); a.raw(0xC2, 0x0C, 0x00)

    # AddRef / Release, every object alike; the last Release frees the memory and the object
    for name in ('ds', 'dsp', 'dsb'):
        a.align()
        a.label('%s_1' % name)
        a.raw(0x8B, 0x44, 0x24, 0x04)                # mov eax, [esp+4]
        a.raw(0xFF, 0x40, P_REFS)                    # inc dword [eax+refs]
        a.raw(0x8B, 0x40, P_REFS, 0xC2, 0x04, 0x00)  # mov eax, [eax+refs]; ret 4
        a.align()
        a.label('%s_2' % name)
        done, nomem = a.fresh(), a.fresh()
        a.raw(0x53, 0x8B, 0x5C, 0x24, 0x08)          # push ebx; mov ebx, [esp+8]
        a.raw(0xFF, 0x4B, P_REFS)                    # dec dword [ebx+refs]
        a.raw(0x8B, 0x43, P_REFS)                    # mov eax, [ebx+refs] (flags kept)
        jcc(a, 0x85, done)
        a.raw(0x8B, 0x43, P_MEM, 0x85, 0xC0)         # mov eax, [ebx+mem]; test eax, eax
        jcc(a, 0x84, nomem)
        a.raw(0x50, 0xFF, 0x15); a.d32(gfree)        # push eax; call [GlobalFree]
        a.label(nomem)
        a.raw(0x53, 0xFF, 0x15); a.d32(gfree)        # push ebx; call [GlobalFree]
        a.raw(0x31, 0xC0)
        a.label(done)
        a.raw(0x5B, 0xC2, 0x04, 0x00)                # pop ebx; ret 4

    # SetCooperativeLevel(this, hwnd, level)
    a.align()
    a.label('ds_6')
    a.raw(0x31, 0xC0, 0xC2, 0x0C, 0x00)

    # CreateSoundBuffer(this, desc, ppBuf, outer)
    a.align()
    a.label('ds_3')
    out, oom, second, newp, give, freeobj = (a.fresh() for _ in range(6))
    a.raw(0x53, 0x56, 0x57)                          # push ebx, esi, edi
    a.raw(0x8B, 0x74, 0x24, 0x14)                    # mov esi, [esp+0x14] desc
    a.raw(0x8B, 0x7C, 0x24, 0x18)                    # mov edi, [esp+0x18] ppBuf
    a.raw(0xBB); a.d32(DSERR_INVALIDPARAM)           # mov ebx, the answer so far
    a.raw(0x85, 0xFF); jcc(a, 0x84, out)
    a.raw(0xC7, 0x07); a.d32(0)                      # *ppBuf = 0
    a.raw(0x85, 0xF6); jcc(a, 0x84, out)
    a.raw(0xF6, 0x46, 0x04, 0x01); jcc(a, 0x84, second)  # test byte [esi+4], DSBCAPS_PRIMARYBUFFER
    # the primary buffer: no format; one per device, a second ask gets it again
    a.raw(0x83, 0x7E, 0x10, 0x00); jcc(a, 0x85, out)  # cmp dword [esi+0x10], 0
    a.raw(0x8B, 0x4C, 0x24, 0x10)                    # mov ecx, [esp+0x10] the device
    a.raw(0x8B, 0x41, P_PRIM, 0x85, 0xC0)            # mov eax, [ecx+prim]; test eax, eax
    jcc(a, 0x84, newp)
    a.raw(0xFF, 0x40, P_REFS)                        # inc dword [eax+refs]
    a.jmp(give)
    a.label(newp)
    a.raw(0xB8); a.d32(tables['dsp'])
    a.call('vds_new')
    a.raw(0x85, 0xC0); jcc(a, 0x84, oom)
    a.raw(0x8B, 0x4C, 0x24, 0x10, 0x89, 0x41, P_PRIM)  # mov ecx, [esp+0x10]; mov [ecx+prim], eax
    a.label(give)
    a.raw(0x89, 0x07, 0x31, 0xDB)                    # mov [edi], eax; xor ebx, ebx
    a.jmp(out)
    # a secondary buffer: a format with a block align, DSBSIZE_MIN..DSBSIZE_MAX bytes
    a.label(second)
    a.raw(0x8B, 0x4E, 0x10, 0x85, 0xC9); jcc(a, 0x84, out)  # mov ecx, [esi+0x10] lpwfxFormat
    a.raw(0x0F, 0xB7, 0x51, 0x0C, 0x85, 0xD2); jcc(a, 0x84, out)  # movzx edx, word [ecx+0xc] nBlockAlign
    a.raw(0x8B, 0x46, 0x08)                          # mov eax, [esi+8] dwBufferBytes
    a.raw(0x83, 0xE8, 0x04)                          # sub eax, 4
    a.raw(0x81, 0xF8); a.d32(0x0FFFFFFF - 4)         # cmp eax, DSBSIZE_MAX - DSBSIZE_MIN
    jcc(a, 0x87, out)                                # ja out
    a.raw(0xB8); a.d32(tables['dsb'])
    a.call('vds_new')
    a.raw(0x85, 0xC0); jcc(a, 0x84, oom)
    a.raw(0x8B, 0x4E, 0x10)                          # mov ecx, [esi+0x10]
    a.raw(0x0F, 0xB7, 0x51, 0x0C, 0x89, 0x50, P_ALIGN)  # movzx edx, word [ecx+0xc]; mov [eax+align], edx
    a.raw(0x8B, 0x51, 0x04)                          # mov edx, [ecx+4] nSamplesPerSec
    a.raw(0x89, 0x50, P_RATE, 0x89, 0x50, P_ORIG)
    a.raw(0x8B, 0x56, 0x08, 0x89, 0x50, P_BYTES)     # mov edx, [esi+8]; mov [eax+bytes], edx
    a.raw(0x50)                                      # push eax (the object)
    a.raw(0x89, 0xC1, 0x89, 0xD0)                    # mov ecx, eax; mov eax, edx
    a.raw(0x31, 0xD2, 0xF7, 0x71, P_ALIGN)           # xor edx, edx; div dword [ecx+align]
    a.raw(0x89, 0x41, P_FRAMES)
    a.raw(0xFF, 0x71, P_BYTES, 0x6A, 0x40)           # push [ecx+bytes]; push GMEM_ZEROINIT
    a.raw(0xFF, 0x15); a.d32(galloc)                 # call [GlobalAlloc]
    a.raw(0x59)                                      # pop ecx (the object)
    a.raw(0x85, 0xC0); jcc(a, 0x84, freeobj)
    a.raw(0x89, 0x41, P_MEM)                         # mov [ecx+mem], eax
    a.raw(0x89, 0x0F, 0x31, 0xDB)                    # mov [edi], ecx; xor ebx, ebx
    a.jmp(out)
    a.label(freeobj)
    a.raw(0x51, 0xFF, 0x15); a.d32(gfree)            # push ecx; call [GlobalFree]
    a.label(oom)
    a.raw(0xBB); a.d32(E_OUTOFMEMORY)
    a.label(out)
    a.raw(0x89, 0xD8, 0x5F, 0x5E, 0x5B, 0xC2, 0x10, 0x00)  # mov eax, ebx; pop edi, esi, ebx; ret 0x10

    # the primary buffer: QueryInterface(this, riid, ppv) as wine's for IDirectSoundBuffer8, the
    # only one asked; SetFormat(this, wfx) taken
    a.align()
    a.label('dsp_0')
    nul = a.fresh()
    a.raw(0x8B, 0x44, 0x24, 0x0C, 0x85, 0xC0); jcc(a, 0x84, nul)  # mov eax, [esp+0xc]; test eax, eax
    a.raw(0xC7, 0x00); a.d32(0)
    a.label(nul)
    a.raw(0xB8); a.d32(E_NOINTERFACE); a.raw(0xC2, 0x0C, 0x00)
    a.align()
    a.label('dsp_14')
    a.raw(0x31, 0xC0, 0xC2, 0x08, 0x00)

    # posat: ebx the buffer -> eax the play cursor in frames (ecx, edx clobbered)
    a.align()
    a.label('posat')
    stopped, ok = a.fresh(), a.fresh()
    a.raw(0x8B, 0x43, P_POS0)                        # mov eax, [ebx+pos0]
    a.raw(0x83, 0x7B, P_PLAY, 0x00); jcc(a, 0x84, stopped)
    a.raw(0xA1); a.d32(var['atime'])                 # mov eax, [atime]
    a.raw(0x2B, 0x43, P_T0)                          # sub eax, [ebx+t0]
    a.raw(0xF7, 0x63, P_RATE)                        # mul dword [ebx+rate]
    a.raw(0xB9); a.d32(1000); a.raw(0xF7, 0xF1)      # mov ecx, 1000; div ecx
    a.raw(0x03, 0x43, P_POS0)                        # add eax, [ebx+pos0]
    a.raw(0x8B, 0x4B, P_FRAMES)                      # mov ecx, [ebx+frames]
    a.raw(0x85, 0xC9); jcc(a, 0x84, stopped)         # an empty buffer: as it is
    a.raw(0x83, 0x7B, P_LOOP, 0x00); jcc(a, 0x84, ok)
    a.raw(0x31, 0xD2, 0xF7, 0xF1, 0x89, 0xD0)        # xor edx, edx; div ecx; mov eax, edx
    a.raw(0xC3)
    a.label(ok)
    a.raw(0x39, 0xC8)                                # cmp eax, ecx
    a.raw(0x76, 0x02, 0x89, 0xC8)                    # jbe +2; mov eax, ecx
    a.label(stopped)
    a.raw(0xC3)
    # settle: ebx the buffer; one not looping that got to its end stops there
    a.align()
    a.label('settle')
    done = a.fresh()
    a.raw(0x83, 0x7B, P_PLAY, 0x00); jcc(a, 0x84, done)
    a.raw(0x83, 0x7B, P_LOOP, 0x00); jcc(a, 0x85, done)
    a.call('posat')
    a.raw(0x3B, 0x43, P_FRAMES); jcc(a, 0x82, done)  # cmp eax, [ebx+frames]; jb
    a.raw(0x89, 0x43, P_POS0)
    a.raw(0xC7, 0x43, P_PLAY); a.d32(0)
    a.label(done)
    a.raw(0xC3)
    # rebase: ebx the buffer; pos0 the cursor now, t0 atime
    a.align()
    a.label('rebase')
    a.call('posat')
    a.raw(0x89, 0x43, P_POS0)
    a.raw(0xA1); a.d32(var['atime'])
    a.raw(0x89, 0x43, P_T0)
    a.raw(0xC3)

    def enter():
        a.raw(0x53, 0x8B, 0x5C, 0x24, 0x08)          # push ebx; mov ebx, [esp+8] the buffer

    def leave(nargs):
        a.raw(0x5B, 0xC2, 4 * nargs, 0x00)           # pop ebx; ret 4n

    def answer(hr, nargs):
        a.raw(0xB8); a.d32(hr); a.raw(0xC2, 4 * nargs, 0x00)

    # GetCurrentPosition(this, pPlay, pWrite): both the model's cursor, in bytes
    a.align()
    a.label('dsb_4')
    enter()
    a.call('settle'); a.call('posat')
    a.raw(0xF7, 0x63, P_ALIGN)                       # mul dword [ebx+align]
    for off in (0x0C, 0x10):
        nul = a.fresh()
        a.raw(0x8B, 0x4C, 0x24, off)                 # mov ecx, [esp+off]
        a.raw(0x85, 0xC9); jcc(a, 0x84, nul)
        a.raw(0x89, 0x01)                            # mov [ecx], eax
        a.label(nul)
    a.raw(0x31, 0xC0)
    leave(3)
    # GetStatus(this, pStatus): DSBSTATUS_PLAYING and DSBSTATUS_LOOPING from the model
    a.align()
    a.label('dsb_9')
    nul = a.fresh()
    enter()
    a.call('settle')
    a.raw(0x8B, 0x43, P_PLAY)                        # mov eax, [ebx+playing]
    a.raw(0x8B, 0x53, P_LOOP, 0x21, 0xC2)            # mov edx, [ebx+looping]; and edx, eax
    a.raw(0xC1, 0xE2, 0x02, 0x09, 0xD0)              # shl edx, 2; or eax, edx
    a.raw(0x8B, 0x4C, 0x24, 0x0C, 0x85, 0xC9); jcc(a, 0x84, nul)
    a.raw(0x89, 0x01)
    a.label(nul)
    a.raw(0x31, 0xC0)
    leave(2)
    # Play(this, reserved, priority, flags)
    a.align()
    a.label('dsb_12')
    enter()
    a.call('settle'); a.call('rebase')
    a.raw(0xC7, 0x43, P_PLAY); a.d32(1)
    a.raw(0x8B, 0x44, 0x24, 0x14)                    # mov eax, [esp+0x14] flags
    a.raw(0x83, 0xE0, 0x01, 0x89, 0x43, P_LOOP)      # and eax, DSBPLAY_LOOPING; mov [ebx+looping], eax
    a.raw(0x31, 0xC0)
    leave(4)
    # Stop(this): the cursor held where it is
    a.align()
    a.label('dsb_18')
    enter()
    a.call('settle'); a.call('rebase')
    a.raw(0xC7, 0x43, P_PLAY); a.d32(0)
    a.raw(0x31, 0xC0)
    leave(1)
    # SetCurrentPosition(this, offset): below the size, to a whole frame, on from now
    a.align()
    a.label('dsb_13')
    bad = a.fresh()
    enter()
    a.raw(0x8B, 0x44, 0x24, 0x0C, 0x3B, 0x43, P_BYTES)  # mov eax, [esp+0xc]; cmp eax, [ebx+bytes]
    jcc(a, 0x83, bad)                                # jae bad
    a.call('settle')
    a.raw(0x8B, 0x44, 0x24, 0x0C)
    a.raw(0x31, 0xD2, 0xF7, 0x73, P_ALIGN)           # xor edx, edx; div dword [ebx+align]
    a.raw(0x89, 0x43, P_POS0)
    a.raw(0xA1); a.d32(var['atime']); a.raw(0x89, 0x43, P_T0)
    a.raw(0x31, 0xC0)
    leave(2)
    a.label(bad)
    a.raw(0xB8); a.d32(DSERR_INVALIDPARAM)
    leave(2)
    # SetFrequency(this, hz): 0 is the format's rate, else DSBFREQUENCY_MIN..MAX
    a.align()
    a.label('dsb_17')
    bad, take, z = a.fresh(), a.fresh(), a.fresh()
    enter()
    a.raw(0x8B, 0x44, 0x24, 0x0C, 0x85, 0xC0); jcc(a, 0x84, take)
    a.raw(0x83, 0xE8, 100)                           # sub eax, 100
    a.raw(0x81, 0xF8); a.d32(200000 - 100)           # cmp eax, 199900
    jcc(a, 0x87, bad)                                # ja bad
    a.label(take)
    a.call('settle'); a.call('rebase')
    a.raw(0x8B, 0x44, 0x24, 0x0C, 0x85, 0xC0); jcc(a, 0x85, z)
    a.raw(0x8B, 0x43, P_ORIG)
    a.label(z)
    a.raw(0x89, 0x43, P_RATE)
    a.raw(0x31, 0xC0)
    leave(2)
    a.label(bad)
    a.raw(0xB8); a.d32(DSERR_INVALIDPARAM)
    leave(2)
    # SetVolume(this, v) -10000..0, SetPan(this, p) -10000..10000: kept
    for label, field, span in (('dsb_15', P_VOL, 10000), ('dsb_16', P_PAN, 20000)):
        a.align()
        a.label(label)
        bad = a.fresh()
        a.raw(0x8B, 0x44, 0x24, 0x08)                # mov eax, [esp+8]
        a.raw(0x81, 0xC0); a.d32(10000)              # add eax, 10000
        a.raw(0x81, 0xF8); a.d32(span)               # cmp eax, span
        jcc(a, 0x87, bad)
        a.raw(0x8B, 0x4C, 0x24, 0x04, 0x8B, 0x54, 0x24, 0x08)  # mov ecx, [esp+4]; mov edx, [esp+8]
        a.raw(0x89, 0x51, field, 0x31, 0xC0, 0xC2, 0x08, 0x00)
        a.label(bad)
        answer(DSERR_INVALIDPARAM, 2)
    # GetVolume(this, pv)
    a.align()
    a.label('dsb_6')
    bad = a.fresh()
    a.raw(0x8B, 0x4C, 0x24, 0x08, 0x85, 0xC9); jcc(a, 0x84, bad)
    a.raw(0x8B, 0x44, 0x24, 0x04, 0x8B, 0x40, P_VOL, 0x89, 0x01)  # mov eax, [esp+4]; mov eax, [eax+vol]; mov [ecx], eax
    a.raw(0x31, 0xC0, 0xC2, 0x08, 0x00)
    a.label(bad)
    answer(DSERR_INVALIDPARAM, 2)
    # Lock(this, offset, bytes, pp1, pn1, pp2, pn2, flags): the buffer's own memory, in two parts
    # when it wraps (DSBLOCK_FROMWRITECURSOR: the cursor's offset; DSBLOCK_ENTIREBUFFER: all of it)
    a.align()
    a.label('dsb_11')
    out, a1, b1, wrap, s1, s2 = (a.fresh() for _ in range(6))
    enter()
    a.raw(0x56, 0x57)                                # push esi, edi: offset +0x14 ... flags +0x2c
    a.raw(0x8B, 0x74, 0x24, 0x14)                    # mov esi, offset
    a.raw(0x8B, 0x7C, 0x24, 0x18)                    # mov edi, bytes
    a.raw(0xF6, 0x44, 0x24, 0x2C, 0x01); jcc(a, 0x84, a1)
    a.call('settle'); a.call('posat')
    a.raw(0xF7, 0x63, P_ALIGN, 0x89, 0xC6)           # mul dword [ebx+align]; mov esi, eax
    a.label(a1)
    a.raw(0xF6, 0x44, 0x24, 0x2C, 0x02); jcc(a, 0x84, b1)
    a.raw(0x8B, 0x7B, P_BYTES)
    a.label(b1)
    a.raw(0xB8); a.d32(DSERR_INVALIDPARAM)
    a.raw(0x3B, 0x7B, P_BYTES); jcc(a, 0x87, out)    # cmp edi, [ebx+bytes]; ja
    a.raw(0x3B, 0x73, P_BYTES); jcc(a, 0x83, out)    # cmp esi, [ebx+bytes]; jae
    a.raw(0x8B, 0x4C, 0x24, 0x1C, 0x85, 0xC9); jcc(a, 0x84, out)  # pp1
    a.raw(0x8B, 0x54, 0x24, 0x20, 0x85, 0xD2); jcc(a, 0x84, out)  # pn1
    a.raw(0x8B, 0x43, P_MEM, 0x01, 0xF0, 0x89, 0x01)  # mov eax, [ebx+mem]; add eax, esi; mov [ecx], eax
    a.raw(0x8B, 0x43, P_BYTES, 0x29, 0xF0)           # mov eax, [ebx+bytes]; sub eax, esi (to the end)
    a.raw(0x39, 0xC7); jcc(a, 0x87, wrap)            # cmp edi, eax; ja wrap
    a.raw(0x89, 0x3A)                                # mov [edx], edi
    a.raw(0x31, 0xFF, 0x31, 0xC0)                    # nothing at the start: edi 0, eax 0
    a.jmp(s1)
    a.label(wrap)
    a.raw(0x89, 0x02, 0x29, 0xC7)                    # mov [edx], eax; sub edi, eax
    a.raw(0x8B, 0x43, P_MEM)                         # the rest from the start
    a.label(s1)
    a.raw(0x8B, 0x4C, 0x24, 0x24, 0x85, 0xC9); jcc(a, 0x84, s2)
    a.raw(0x89, 0x01)
    a.label(s2)
    s3 = a.fresh()
    a.raw(0x8B, 0x4C, 0x24, 0x28, 0x85, 0xC9); jcc(a, 0x84, s3)
    a.raw(0x89, 0x39)
    a.label(s3)
    a.raw(0x31, 0xC0)
    a.label(out)
    a.raw(0x5F, 0x5E)
    leave(8)
    # Unlock(this, p1, n1, p2, n2), Restore(this), SetFormat(this, wfx) of a secondary buffer
    a.align()
    a.label('dsb_19')
    a.raw(0x31, 0xC0, 0xC2, 0x14, 0x00)
    a.align()
    a.label('dsb_20')
    a.raw(0x31, 0xC0, 0xC2, 0x04, 0x00)
    a.align()
    a.label('dsb_14')
    answer(DSERR_INVALIDCALL, 2)


def emit_vclock(a, slots, sleep_slot, entry, fps, rand=None, gate=False, h=None):
    """rand: (iat slot of MSVCR80 rand, the OutputDebugStringA slot, Hooks) for --trace-rand;
    gate: the input gate (emit_gate), h the Hooks for its line"""
    var = {}
    for n in ('vpass', 'started', 'sub', 'tstarted', 'period', 'lag', 'nlo', 'nhi', 'patched', 'tmp', 'tmp2',
              'realqpc', 'realqpf', 'realsleep', 'realrand', 'rcaller', 'mpolls', 'kpolls', 'gatetimeouts'):
        var[n] = a.here
        a.d32(0)
    POLLS['m'], POLLS['k'] = var['mpolls'], var['kpolls']
    var['vms'] = a.here; a.d32(VBASE)
    var['atime'] = a.here; a.d32(VBASE)  # the sound buffers' time: [vms], or a timer's due time
    var['gateoff'] = a.here; a.d32(0)
    POLLS['gateoff'] = var['gateoff']
    var['qlo'] = a.here; a.d32((VBASE * 1000000) & 0xffffffff)
    var['qhi'] = a.here; a.d32((VBASE * 1000000) >> 32)
    saves = {}
    for slot, _ in slots:
        saves[slot] = a.here
        a.d32(0)
    if FAST:
        emit_fast(a, var)
        emit_dsound(a, var, GALLOC_SLOT, GFREE_SLOT, ODS_SLOT)

    # the stand-ins
    a.align()
    a.label('v_ms')                                  # GetTickCount / timeGetTime
    a.raw(0xA1); a.d32(var['vms'])                   # mov eax, [vms]
    a.raw(0xC3)
    a.align()
    a.label('v_qpc')                                 # QueryPerformanceCounter(LARGE_INTEGER*)
    a.raw(0x8B, 0x44, 0x24, 0x04)                    # mov eax, [esp+4]
    a.raw(0x8B, 0x0D); a.d32(var['sub'])             # mov ecx, [sub]
    a.raw(0xFF, 0x05); a.d32(var['sub'])             # inc dword [sub]
    a.raw(0x8B, 0x15); a.d32(var['qlo'])             # mov edx, [qlo]
    a.raw(0x01, 0xCA, 0x89, 0x10)                    # add edx, ecx; mov [eax], edx
    a.raw(0x8B, 0x15); a.d32(var['qhi'])             # mov edx, [qhi]
    a.raw(0x83, 0xD2, 0x00, 0x89, 0x50, 0x04)        # adc edx, 0; mov [eax+4], edx
    a.raw(0xB8); a.d32(1); a.raw(0xC2, 0x04, 0x00)   # return 1, ret 4
    a.align()
    a.label('v_qpf')                                 # QueryPerformanceFrequency(LARGE_INTEGER*)
    a.raw(0x8B, 0x44, 0x24, 0x04)                    # mov eax, [esp+4]
    a.raw(0xC7, 0x00); a.d32(1000000000)             # [eax] = 1e9
    a.raw(0xC7, 0x40, 0x04); a.d32(0)                # [eax+4] = 0
    a.raw(0xB8); a.d32(1); a.raw(0xC2, 0x04, 0x00)
    if rand:
        # rand(): the real one, then "rnd XXXXXXXX@CALLER" with the value and the return
        # address (BLOOMOO_TRACERAND=1 in the rewrite prints the value from crtRand; diff.py
        # leaves the caller out)
        _, ods, h = rand
        a.align()
        a.label('v_rand')
        a.raw(0x8B, 0x04, 0x24)                      # mov eax, [esp]
        a.raw(0xA3); a.d32(var['rcaller'])           # mov [rcaller], eax
        a.raw(0xFF, 0x15); a.d32(var['realrand'])    # call [realrand]
        a.raw(0x60, 0x9C, 0xFC)                      # pushad; pushfd; cld
        a.raw(0x81, 0xEC); a.d32(FRAME)              # sub esp, FRAME
        a.raw(0x89, 0xE7)                            # mov edi, esp
        h.lit('rnd ')
        a.raw(0x8B, 0x84, 0x24); a.d32(FRAME + 4 + 0x1c)  # mov eax, the saved eax
        a.call('hex')
        a.raw(0xC6, 0x07, 0x40, 0x47)                # mov byte [edi], '@'; inc edi
        a.raw(0xA1); a.d32(var['rcaller'])           # mov eax, [rcaller]
        a.call('hex')
        a.raw(0xC6, 0x07, 0x00)                      # mov byte [edi], 0
        a.raw(0x89, 0xE0, 0x50)                      # mov eax, esp; push eax
        a.raw(0xFF, 0x15); a.d32(ods)                # call [OutputDebugStringA]
        a.raw(0x81, 0xC4); a.d32(FRAME)              # add esp, FRAME
        a.raw(0x9D, 0x61, 0xC3)                      # popfd; popad; ret

    # vtick: called from the tick hook (inside its pushad), moves the clock on and waits
    a.align()
    a.label('vtick')
    first, comp = a.fresh(), a.fresh()
    a.raw(0x80, 0x3D); a.d32(var['started']); a.raw(0x00)  # cmp byte [started], 0
    jcc(a, 0x84, first)
    a.raw(0xFF, 0x05); a.d32(var['vpass'])           # inc dword [vpass]
    a.jmp(comp)
    a.label(first)
    a.raw(0xC6, 0x05); a.d32(var['started']); a.raw(0x01)
    a.label(comp)
    a.raw(0xA1); a.d32(var['vpass'])                 # mov eax, [vpass]
    a.raw(0x69, 0xC0); a.d32(1000)                   # imul eax, eax, 1000
    a.raw(0x05); a.d32(fps - 1)                      # add eax, fps-1 (ceil)
    a.raw(0x31, 0xD2, 0xB9); a.d32(fps)              # xor edx, edx; mov ecx, fps
    a.raw(0xF7, 0xF1)                                # div ecx
    a.raw(0x05); a.d32(VBASE)                        # add eax, VBASE
    a.raw(0xA3); a.d32(var['vms'])                   # mov [vms], eax
    a.raw(0xB9); a.d32(1000000)                      # mov ecx, 1e6
    a.raw(0xF7, 0xE1)                                # mul ecx
    a.raw(0xC7, 0x05); a.d32(var['sub']); a.d32(0)   # mov dword [sub], 0
    a.raw(0x89, 0x15); a.d32(var['qhi'])             # mov [qhi], edx
    a.raw(0xA3); a.d32(var['qlo'])                   # mov [qlo], eax
    a.raw(0xA1); a.d32(var['vms'])                   # mov eax, [vms]
    a.raw(0xA3); a.d32(var['atime'])                 # mov [atime], eax
    if gate:
        emit_gate(a, var, h)
    if FAST:
        if END_PASSES:
            # the pass after the last: the main thread stops for good before its tick line,
            # so every run of the same config ends on the same line
            go, hold = a.fresh(), a.fresh()
            a.raw(0x81, 0x3D); a.d32(var['vpass']); a.d32(END_PASSES)  # cmp dword [vpass], N
            jcc(a, 0x82, go)                         # jb go
            a.label(hold)
            a.raw(0x6A, 0xFF)                        # push INFINITE
            a.raw(0xFF, 0x15); a.d32(var['realsleep'])
            a.jmp(hold)
            a.label(go)
        # no real time schedule: the pass runs as soon as the last one is done
        a.raw(0xC3)
    # the real time schedule
    have, wait, reset, ok, now = a.fresh(), a.fresh(), a.fresh(), a.fresh(), a.fresh()

    def realnow():
        a.raw(0x68); a.d32(var['tmp'])               # push offset tmp
        a.raw(0xFF, 0x15); a.d32(var['realqpc'])     # call [realqpc]
        a.raw(0xA1); a.d32(var['tmp'])               # mov eax, [tmp]
        a.raw(0x8B, 0x15); a.d32(var['tmp2'])        # mov edx, [tmp+4]
    assert var['tmp2'] == var['tmp'] + 4
    realnow()
    a.raw(0x80, 0x3D); a.d32(var['tstarted']); a.raw(0x00)
    jcc(a, 0x85, have)
    a.raw(0xC6, 0x05); a.d32(var['tstarted']); a.raw(0x01)
    a.jmp(reset)
    a.label(have)
    a.raw(0x8B, 0x0D); a.d32(var['period'])          # mov ecx, [period]
    a.raw(0x01, 0x0D); a.d32(var['nlo'])             # add [nlo], ecx
    a.raw(0x83, 0x15); a.d32(var['nhi']); a.raw(0x00)  # adc dword [nhi], 0
    a.label(now)
    a.raw(0x89, 0xC6, 0x89, 0xD7)                    # mov esi, eax; mov edi, edx
    a.raw(0x2B, 0x35); a.d32(var['nlo'])             # sub esi, [nlo]
    a.raw(0x1B, 0x3D); a.d32(var['nhi'])             # sbb edi, [nhi]
    jcc(a, 0x88, wait)                               # js wait (early)
    a.raw(0x85, 0xFF)                                # test edi, edi
    jcc(a, 0x85, reset)                              # far behind
    a.raw(0x3B, 0x35); a.d32(var['lag'])             # cmp esi, [lag]
    jcc(a, 0x86, ok)                                 # jbe ok (caught up by the next passes)
    a.label(reset)
    a.raw(0xA3); a.d32(var['nlo'])                   # mov [nlo], eax
    a.raw(0x89, 0x15); a.d32(var['nhi'])             # mov [nhi], edx
    a.label(ok)
    a.raw(0xC3)
    a.label(wait)
    a.raw(0x6A, 0x01)                                # push 1
    a.raw(0xFF, 0x15); a.d32(var['realsleep'])       # call [realsleep]
    realnow()
    a.jmp(now)

    # in front of the entry point: the real pointers kept, the stand-ins put in
    a.align()
    a.label('ventry')
    skip = a.fresh()
    a.raw(0x60, 0x9C)                                # pushad; pushfd
    a.raw(0x80, 0x3D); a.d32(var['patched']); a.raw(0x00)
    jcc(a, 0x85, skip)
    a.raw(0xC6, 0x05); a.d32(var['patched']); a.raw(0x01)
    for slot, stub in slots:
        a.raw(0xA1); a.d32(slot)                     # mov eax, [slot]
        a.raw(0xA3); a.d32(saves[slot])              # mov [save], eax
        if stub == 'v_qpc':
            a.raw(0xA3); a.d32(var['realqpc'])
        if stub == 'v_qpf':
            a.raw(0xA3); a.d32(var['realqpf'])
        if stub == 'v_rand':
            a.raw(0xA3); a.d32(var['realrand'])
        a.raw(0xC7, 0x05); a.d32(slot)               # mov dword [slot], stub
        a.fix.append((len(a.b), stub, 'abs'))
        a.d32(0)
    a.raw(0xA1); a.d32(sleep_slot)                   # mov eax, [Sleep]
    a.raw(0xA3); a.d32(var['realsleep'])
    a.raw(0x68); a.d32(var['tmp'])                   # push offset tmp
    a.raw(0xFF, 0x15); a.d32(var['realqpf'])         # call [realqpf]
    a.raw(0xA1); a.d32(var['tmp'])                   # mov eax, [tmp] (the low half)
    a.raw(0x31, 0xD2, 0xB9); a.d32(fps)              # xor edx, edx; mov ecx, fps
    a.raw(0xF7, 0xF1)                                # div ecx
    a.raw(0xA3); a.d32(var['period'])
    a.raw(0x69, 0xC0); a.d32(LAG)                    # imul eax, eax, LAG
    a.raw(0xA3); a.d32(var['lag'])
    a.label(skip)
    a.raw(0x9D, 0x61)                                # popfd; popad
    a.jmp(entry)


# --fixed-random (with BLOOMOO_FIXEDRANDOM=1 in the rewrite): every srand point seeds 0 and the
# counter half of CXRandom is 0. the seeds: srand(time(0)) in the static CXRandom ctor (body
# 0x100fb4b0) and in the variables' RANDOM (body 0x1009b3d0), srand(GetTickCount()) in the
# CWindow ctor (body 0x101026c0); each is CALL [time / GetTickCount] (6 bytes) then PUSH EAX,
# made XOR EAX,EAX and four NOPs (the cdecl caller still pops the same). the counter:
# CXRandom::random 0x10006b22 / 0x10002dd8 and random_vector 0x100027ac (bodies 0x100fb4f0,
# 0x100fb530, 0x100fb560) do RDTSC; SHR EAX,1 then XOR EDX,EDX: made XOR EAX,EAX and two NOPs
SEED_SITES = []   # resolve_sites
RDTSC_SITES = []


def patch_random(img, secs, pe):
    srand = find_iat(img, secs, pe, b'MSVCR80.dll', b'srand')
    for va, dll, fn in SEED_SITES:
        off = va2off(secs, va)
        want = bytes([0xFF, 0x15]) + struct.pack('<I', find_iat(img, secs, pe, dll, fn)) + bytes([0x50, 0xFF, 0x15]) + struct.pack('<I', srand)
        assert bytes(img[off:off + 13]) == want, 'unexpected bytes at %#x' % va
        img[off:off + 6] = bytes([0x31, 0xC0, 0x90, 0x90, 0x90, 0x90])
    for va in RDTSC_SITES:
        off = va2off(secs, va)
        assert bytes(img[off:off + 6]) == bytes([0x0F, 0x31, 0xD1, 0xE8, 0x31, 0xD2]), 'unexpected bytes at %#x' % va
        img[off:off + 4] = bytes([0x31, 0xC0, 0x90, 0x90])


def exports(img, secs, pe):
    exp = struct.unpack_from('<I', img, pe + 24 + 96)[0] + BASE
    o = va2off(secs, exp)
    nf, nn, af, an, ao = struct.unpack_from('<IIIII', img, o + 20)
    out = {}
    for i in range(nn):
        name = cstr(img, va2off(secs, BASE + struct.unpack_from('<I', img, va2off(secs, BASE + an) + i * 4)[0]))
        idx = struct.unpack_from('<H', img, va2off(secs, BASE + ao) + i * 2)[0]
        out[name.decode()] = BASE + struct.unpack_from('<I', img, va2off(secs, BASE + af) + idx * 4)[0]
    return out


def code_sites(img, secs, code):
    text = next(s for s in secs if s[0] == '.text')
    lo, hi = text[3], text[3] + text[4]
    out, i = [], lo - 1
    while True:
        i = img.find(code, i + 1, hi)
        if i < 0:
            return out
        out.append(text[1] + i - text[3])


def one_site(img, secs, code, what):
    sites = code_sites(img, secs, code)
    assert len(sites) == 1, '%s: %d matches' % (what, len(sites))
    return sites[0]


def resolve_sites(img, secs, pe):
    """the trace's addresses in this dll, RiKN's or RiKWA's, from its own exports and code"""
    global MOUSE_GDD, KEYB_GDD, CURSOR_CALL, S2C_CALL, TIMER_OBJ, TIMER_FN, HOOKS
    exp = exports(img, secs, pe)
    HOOKS[:] = [(exp[n], body) for n, body in HOOK_EXPORTS]
    TIMER_FN = exp['?GetTickCount@CHiResTimer@BlooMooDLL@@QAEKXZ']
    mouse = one_site(img, secs, MOUSE_CODE, 'mouse GetDeviceData')
    keyb = one_site(img, secs, KEYB_CODE, 'keyboard GetDeviceData')
    MOUSE_GDD, KEYB_GDD = (mouse, MOUSE_CODE), (keyb, KEYB_CODE)
    # the keyboard tick's own MOV ECX, timer right behind its GetDeviceData
    off = va2off(secs, keyb) + len(KEYB_CODE)
    assert img[off] == 0xB9, 'no timer after the keyboard read'
    TIMER_OBJ = struct.unpack_from('<I', img, off + 1)[0]
    # GetCursorPos and ScreenToClient are called elsewhere too: the mouse tick's are the first
    # ones behind its GetDeviceData, in the same body
    def after_mouse(fn):
        sites = code_sites(img, secs, bytes([0xFF, 0x15]) + struct.pack('<I', find_iat(img, secs, pe, b'USER32.dll', fn)))
        va = min(x for x in sites if x > mouse)
        assert va - mouse < 0x400, fn
        return va
    CURSOR_CALL = after_mouse(b'GetCursorPos')
    S2C_CALL = after_mouse(b'ScreenToClient')
    srand = find_iat(img, secs, pe, b'MSVCR80.dll', b'srand')
    tail = bytes([0x50, 0xFF, 0x15]) + struct.pack('<I', srand)
    SEED_SITES[:] = []
    for dll, fn, n in ((b'MSVCR80.dll', b'_time64', 2), (b'KERNEL32.dll', b'GetTickCount', 1)):
        sites = code_sites(img, secs, bytes([0xFF, 0x15]) + struct.pack('<I', find_iat(img, secs, pe, dll, fn)) + tail)
        # a third _time64 seed sits in front of another import call (0x100ea85c): not one of ours,
        # it was never patched in RiKN either
        sites = [x for x in sites if img[va2off(secs, x) + 13:va2off(secs, x) + 15] != b'\xff\x15']
        assert len(sites) == n, '%s seeds: %d' % (fn, len(sites))
        SEED_SITES.extend((va, dll, fn) for va in sites)
    # the 42 byte patch's counter: NOP (4), RDTSC, SHR EAX,1, XOR EDX,EDX
    RDTSC_SITES[:] = [va + 4 for va in code_sites(img, secs, bytes([0x0F, 0x1F, 0x40, 0x00, 0x0F, 0x31, 0xD1, 0xE8, 0x31, 0xD2]))]
    assert len(RDTSC_SITES) == 3, 'rdtsc sites: %d' % len(RDTSC_SITES)


def resolve_fast_sites(img, secs, pe):
    """--fast's places in this dll: CWindow::Tick's one call of CSoundManager::domodal, and the
    CreateThread of the input thread in the CWindow constructor (RiKwA 0x10103363). that thread
    (RiKwA 0x10101250) loops Sleep(16), waits for the window to be active (+0xc4), then ticks
    every poller of +0xb4 under the critical section +0x34; CWindow::Tick (RiKwA body
    0x101019xx) does the same itself, before CXTimer::domodal, when +0x30 (the thread) is 0"""
    exp = exports(img, secs, pe)
    out = {'dm_thunk': exp[POST_DOMODAL]}
    tick = thunk_target(img, secs, exp['?Tick@CWindow@BlooMooDLL@@QAEHXZ'])
    o = va2off(secs, tick)
    calls = [tick + k for k in range(0x300) if img[o + k] == 0xE8 and
             tick + k + 5 + struct.unpack_from('<i', img, o + k + 1)[0] == out['dm_thunk']]
    assert len(calls) == 1, 'CWindow::Tick: %d calls of CSoundManager::domodal' % len(calls)
    out['dm_call'] = calls[0]
    ct = find_iat(img, secs, pe, b'KERNEL32.dll', b'CreateThread')
    sleep = find_iat(img, secs, pe, b'KERNEL32.dll', b'Sleep')
    loop = bytes([0x53, 0x8B, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x8B, 0xBB, 0xB4, 0, 0, 0, 0x8B, 0xFF,
                  0x6A, 0x10, 0xFF, 0x15]) + struct.pack('<I', sleep)
    found = []
    for site in code_sites(img, secs, bytes([0x68, 0, 0, 2, 0, 0x53, 0xFF, 0x15]) + struct.pack('<I', ct)):
        so = va2off(secs, site)
        if img[so - 5] != 0x68:
            continue
        start = thunk_target(img, secs, struct.unpack_from('<I', img, so - 4)[0])
        if bytes(img[va2off(secs, start):va2off(secs, start) + len(loop)]) == loop:
            found.append(site + 6)
    assert len(found) == 1, 'input thread: %d CreateThread sites' % len(found)
    out['input_thread'] = found[0]
    return out


def emit_helpers(a):
    """append, append_n and hex, the line builders every hook calls"""
    a.align()
    # append: copy the zero terminated string at esi (may be null) to edi
    a.label('append')
    a.raw(0x85, 0xF6, 0x74, 0x08, 0xAC, 0x84, 0xC0, 0x74, 0x03, 0xAA, 0xEB, 0xF8, 0xC3)
    a.align()
    # append_n: copy ecx bytes (at most 300) from esi (may be null) to edi
    a.label('append_n')
    a.raw(0x85, 0xF6, 0x74, 0x0F)                    # test esi, esi; jz ret
    a.raw(0x81, 0xF9); a.d32(300)                    # cmp ecx, 300
    a.raw(0x76, 0x05)                                # jbe +5
    a.raw(0xB9); a.d32(300)                          # mov ecx, 300
    a.raw(0xF3, 0xA4, 0xC3)                          # rep movsb; ret
    # hex: eax as 8 hex digits at edi
    a.align()
    digits = a.here
    a.b += b'0123456789abcdef'
    a.label('hex')
    a.raw(0xB9); a.d32(8)                            # mov ecx, 8
    a.raw(0xC1, 0xC0, 0x04, 0x89, 0xC2, 0x83, 0xE2, 0x0F)  # rol eax,4; mov edx,eax; and edx,15
    a.raw(0x8A, 0x92); a.d32(digits)                 # mov dl, [digits+edx]
    a.raw(0x88, 0x17, 0x47, 0xE2, 0xED, 0xC3)        # mov [edi],dl; inc edi; loop; ret


def main():
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
        print(__doc__.strip())
        sys.exit(0)
    args = sys.argv[1:]
    events, fps, base_scene = None, 60, 0
    if '--base-scene' in args:
        i = args.index('--base-scene'); base_scene = int(args[i + 1]); del args[i:i + 2]
    if '--events' in args:
        i = args.index('--events'); events = args[i + 1]; del args[i:i + 2]
    if '--fps' in args:
        i = args.index('--fps'); fps = int(args[i + 1]); del args[i:i + 2]
    global VCLOCK, FAST, END_PASSES
    if '--end-passes' in args:
        i = args.index('--end-passes'); END_PASSES = int(args[i + 1]); del args[i:i + 2]
    VCLOCK = '--virtual-clock' in args
    FAST = '--fast' in args
    assert FAST or not END_PASSES, '--end-passes needs --fast'
    assert not FAST or (VCLOCK and events is not None), '--fast needs --virtual-clock and --events'
    fixed_random = '--fixed-random' in args
    trace_rand = '--trace-rand' in args
    assert VCLOCK or not trace_rand, '--trace-rand needs --virtual-clock (its entry stub)'
    trace_input = '--trace-input' in args
    trace_apos = '--trace-apos' in args
    only = None
    if '--only' in args:
        i = args.index('--only'); only = set(args[i + 1].split(',')); del args[i:i + 2]
        assert 'tick' in only, '--only needs tick (the pass clock and the run length hang on it)'
        trace_rand = trace_rand and 'rnd' in only
    args = [x for x in args if x not in ('--virtual-clock', '--fixed-random', '--trace-rand', '--trace-input', '--trace-apos', '--print-sites', '--fast')]
    src, dst = args[0], args[1]
    img = bytearray(open(src, 'rb').read())
    pe = struct.unpack_from('<I', img, 0x3c)[0]
    nsec = struct.unpack_from('<H', img, pe + 6)[0]
    opt = struct.unpack_from('<H', img, pe + 20)[0]
    assert struct.unpack_from('<I', img, pe + 24 + 28)[0] == BASE
    secs = []
    o = pe + 24 + opt
    for i in range(nsec):
        name = img[o:o + 8].rstrip(b'\0').decode()
        vs, va, rs, ro = struct.unpack_from('<IIII', img, o + 8)
        secs.append((name, BASE + va, vs, ro, rs, o))
        o += 40
    ods = find_iat(img, secs, pe, b'KERNEL32.dll', b'OutputDebugStringA')
    resolve_sites(img, secs, pe)
    if '--print-sites' in sys.argv:
        print('hooks', [hex(t) for t, _ in HOOKS], 'mouse %#x keyb %#x cursor %#x s2c %#x timer %#x %#x' % (MOUSE_GDD[0], KEYB_GDD[0], CURSOR_CALL, S2C_CALL, TIMER_OBJ, TIMER_FN))
        print('seeds', [hex(s[0]) for s in SEED_SITES], 'rdtsc', [hex(s) for s in RDTSC_SITES])
    if trace_apos:
        HOOKS.append((exports(img, secs, pe)[APOS_EXPORT], body_apos))
    if trace_input:
        exp = exports(img, secs, pe)
        HOOKS.extend((exp[n], body_itick) for n in INPUT_EXPORTS)
    if only is not None:
        HOOKS[:] = [(t, body_scene_count if b is body_scene else b) for t, b in HOOKS
                    if HOOK_KEYS[b] in only or b is body_scene]

    # a new RWX section after the last one (the headers have room for one more entry)
    salign = struct.unpack_from('<I', img, pe + 24 + 32)[0]
    falign = struct.unpack_from('<I', img, pe + 24 + 36)[0]
    size_image = struct.unpack_from('<I', img, pe + 24 + 56)[0]
    assert o + 40 <= struct.unpack_from('<I', img, pe + 24 + 60)[0], 'no room for a section header'
    sec_va = BASE + size_image
    raw_off = (len(img) + falign - 1) & ~(falign - 1)

    a = Asm(sec_va)
    h = Hooks(a, ods)
    global SCENES_VAR
    SCENES_VAR = a.here
    a.d32(0)
    for s in STRINGS:
        h.strings[s] = a.here
        a.b += s.encode() + b'\0'
    emit_helpers(a)

    entry_rva = struct.unpack_from('<I', img, pe + 24 + 16)[0]
    if VCLOCK:
        slots = [(find_iat(img, secs, pe, d, f), stub) for d, f, stub in TIME_IMPORTS]
        rand = None
        if trace_rand:
            rslot = find_iat(img, secs, pe, b'MSVCR80.dll', b'rand')
            slots.append((rslot, 'v_rand'))
            rand = (rslot, ods, h)
        if FAST:
            global DSC_SLOT, GALLOC_SLOT, GFREE_SLOT, ODS_SLOT
            DSC_SLOT = find_iat(img, secs, pe, b'DSOUND.dll', DSC8_ORDINAL)
            GALLOC_SLOT = find_iat(img, secs, pe, b'KERNEL32.dll', b'GlobalAlloc')
            GFREE_SLOT = find_iat(img, secs, pe, b'KERNEL32.dll', b'GlobalFree')
            ODS_SLOT = ods
            slots += [(find_iat(img, secs, pe, d, f), stub) for d, f, stub in FAST_IMPORTS] + [(DSC_SLOT, 'v_dsc8')]
            fast_sites = resolve_fast_sites(img, secs, pe)
            a.labels['dm_thunk'] = fast_sites['dm_thunk']
        emit_vclock(a, slots, find_iat(img, secs, pe, b'KERNEL32.dll', b'Sleep'), BASE + entry_rva, fps, rand,
                    gate=events is not None and not FAST, h=h)
    starts = [(thunk, h.hook(img, secs, thunk, body)) for thunk, body in HOOKS]
    mouse = keys = []
    if events is not None:
        mouse, keys = parse_events(events, fps)
        emit_replay(a, mouse, keys, base_scene, VBASE if VCLOCK and base_scene == 0 else 0)
    a.resolve()
    assert len(a.b) <= SEC_SIZE, 'section too small'

    # the section: .trace, readable, writable (the replay state), code
    hdr = struct.pack('<8sIIIIIIHHI', b'.trace', SEC_SIZE, sec_va - BASE, SEC_SIZE, raw_off,
                      0, 0, 0, 0, 0xE0000020)
    img[o:o + 40] = hdr
    struct.pack_into('<H', img, pe + 6, nsec + 1)
    struct.pack_into('<I', img, pe + 24 + 56, size_image + ((SEC_SIZE + salign - 1) & ~(salign - 1)))
    img += bytes(raw_off - len(img))
    img += bytes(a.b) + bytes(SEC_SIZE - len(a.b))
    for thunk, start in starts:
        struct.pack_into('<i', img, va2off(secs, thunk) + 1, start - (thunk + 5))
    if VCLOCK:
        struct.pack_into('<I', img, pe + 24 + 16, a.labels['ventry'] - BASE)
    if FAST:
        va = fast_sites['dm_call']
        struct.pack_into('<i', img, va2off(secs, va) + 1, a.labels['dm_post'] - (va + 5))
        # no input thread: add esp, 24 (CreateThread's six arguments); xor eax, eax; nop. a zero
        # handle at CWindow+0x30 makes CWindow::Tick poll the devices itself
        off = va2off(secs, fast_sites['input_thread'])
        img[off:off + 6] = bytes([0x83, 0xC4, 0x18, 0x31, 0xC0, 0x90])
    if fixed_random:
        patch_random(img, secs, pe)
    if events is not None:
        for (va, orig), target in ((MOUSE_GDD, 'gdd_mouse'), (KEYB_GDD, 'gdd_keyb')):
            off = va2off(secs, va)
            assert bytes(img[off:off + 10]) == orig, 'unexpected bytes at %#x' % va
            # push 0x14; push eax; call stub; nop; nop (the stub pops the five arguments)
            img[off:off + 10] = bytes([0x6A, 0x14, 0x50, 0xE8]) + struct.pack('<i', a.labels[target] - (va + 8)) + b'\x90\x90'
        for va, target in ((CURSOR_CALL, 'cursorpos'), (S2C_CALL, 's2c')):
            off = va2off(secs, va)
            assert img[off] == 0xFF and img[off + 1] == 0x15
            img[off:off + 6] = bytes([0xE8]) + struct.pack('<i', a.labels[target] - (va + 5)) + b'\x90'
    open(dst, 'wb').write(img)
    print('section %#x, %d bytes used, %d hooks%s%s%s' % (sec_va, len(a.b), len(starts),
          ', replay %d mouse / %d key events' % (len(mouse), len(keys)) if events is not None else '',
          ', virtual clock %d passes/s' % fps if VCLOCK else '', ', fixed random' if fixed_random else '') + (', fast' if FAST else ''))


if __name__ == '__main__':
    main()
