#include "formats/reach.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>

namespace bloomoo::formats {

namespace {

std::string upper(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}
bool nameChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }
bool isName(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (!nameChar(c)) return false;
    return true;
}
bool quoted(const std::string& s) {
    return s.size() >= 2 && s.front() == '"' && s.back() == '"' && s.find('"', 1) == s.size() - 1;
}

// the closing bracket of the call whose '(' is at `open`, npos when the line ends first
size_t closing(const std::string& line, size_t open) {
    int depth = 0;
    bool q = false;
    for (size_t i = open; i < line.size(); i++) {
        char c = line[i];
        if (c == '"') q = !q;
        if (q) continue;
        if (c == '(') depth++;
        if (c == ')' && --depth == 0) return i;
    }
    return std::string::npos;
}

ReachIndex::Arg classify(const std::string& raw) {
    ReachIndex::Arg a;
    std::string s = trim(raw);
    if (quoted(s)) {
        a.kind = ReachIndex::Arg::Lit;
        a.a = upper(s.substr(1, s.size() - 2));
        return a;
    }
    // a number as it is ("0"): a value, no variable
    if (!s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit((unsigned char)c) || c == '-' || c == '.'; })) {
        a.kind = ReachIndex::Arg::Lit;
        a.a = s;
        return a;
    }
    if (isName(s)) {
        a.kind = ReachIndex::Arg::Var;
        a.a = upper(s);
        return a;
    }
    // STORE^GET("KEY")
    size_t hat = s.find('^');
    if (hat != std::string::npos && isName(s.substr(0, hat)) && upper(s.substr(hat + 1, 4)) == "GET(" &&
        closing(s, hat + 4) == s.size() - 1) {
        auto in = splitArgs(s.substr(hat + 5, s.size() - hat - 6));
        if (in.size() == 1 && quoted(trim(in[0]))) {
            a.kind = ReachIndex::Arg::Store;
            a.a = upper(s.substr(0, hat));
            std::string k = trim(in[0]);
            a.b = upper(k.substr(1, k.size() - 2));
            return a;
        }
    }
    // $1: an argument of the behaviour the code is in (the caller fills in which)
    if (s.size() >= 2 && s[0] == '$' && std::all_of(s.begin() + 1, s.end(), [](char c) { return std::isdigit((unsigned char)c); })) {
        a.kind = ReachIndex::Arg::Param;
        a.b = s.substr(1);
        return a;
    }
    a.kind = ReachIndex::Arg::Expr;
    a.a = s;
    return a;
}

}

std::vector<std::string> splitArgs(const std::string& inside) {
    std::vector<std::string> out;
    int depth = 0;
    bool q = false;
    std::string cur;
    for (char c : inside) {
        if (c == '"') q = !q;
        if (!q) {
            if (c == '(') depth++;
            if (c == ')') depth--;
            if (c == ',' && depth == 0) {
                out.push_back(cur);
                cur.clear();
                continue;
            }
        }
        cur += c;
    }
    if (!trim(cur).empty() || !out.empty()) out.push_back(cur);
    return out;
}

void ReachIndex::add(const std::string& path, const std::vector<std::string>& lines) {
    for (const std::string& line : lines) {
        // a variable's starting value: NAME:VALUE=X
        size_t colon = line.find(':');
        if (colon != std::string::npos && isName(line.substr(0, colon)) && upper(line.substr(colon + 1, 6)) == "VALUE=") {
            std::string v = trim(line.substr(colon + 7));
            if (!v.empty()) {
                Call c;
                c.file = path;
                c.arg.kind = Arg::Lit;
                c.arg.a = upper(quoted(v) ? v.substr(1, v.size() - 2) : v);
                c.text = line;
                varSets[upper(line.substr(0, colon))].push_back(c);
            }
        }
        // the object whose code this line is (NAME:CODE={...}, NAME:ONDONE={...}): where $1 comes from
        std::string owner = colon != std::string::npos && isName(line.substr(0, colon)) ? upper(line.substr(0, colon)) : "";
        if (owner == "__INIT__" && upper(line.substr(colon + 1, 5)) == "CODE=") {
            auto& in = inits[path];
            in.insert("__INIT__");
            for (auto& w : quotedWords({line})) in.insert(w);
        }
        auto arg = [&](const std::string& raw) {
            Arg x = classify(raw);
            if (x.kind == Arg::Param) x.a = owner;
            return x;
        };
        // every OBJ^METHOD( on the line
        for (size_t hat = line.find('^'); hat != std::string::npos; hat = line.find('^', hat + 1)) {
            size_t a = hat;
            while (a > 0 && nameChar(line[a - 1])) a--;
            size_t me = hat + 1;
            while (me < line.size() && nameChar(line[me])) me++;
            // the method's name, then its bracket, spaces between allowed (risp's TRAMPOLINA: Ratunek^goto ("14perly"))
            size_t m = me;
            while (m < line.size() && line[m] == ' ') m++;
            if (a == hat || me == hat + 1 || m >= line.size() || line[m] != '(') continue;
            std::string obj = upper(line.substr(a, hat - a)), method = upper(line.substr(hat + 1, me - hat - 1));
            if (method != "GOTO" && method != "SET" && method != "GSET" && method != "RUN" && method != "RUNC" && method != "ADD") continue;
            size_t end = closing(line, m);
            if (end == std::string::npos) continue;
            auto args = splitArgs(line.substr(m + 1, end - m - 1));
            Call c;
            c.file = path;
            c.text = line.substr(a, end + 1 - a);
            c.owner = owner;
            if (method == "RUN" || method == "RUNC") runs[obj].push_back({path, args});
            // X^RUN("EPISODE", "GOTO", target): the episode's goto called by name (risp's MENUGLOWNE goes to the
            // scene a chapter was left in: menuglowne^run("Ratunek","Goto",saverozdzial1))
            if (method == "RUN" && args.size() == 3 && quoted(trim(args[0])) && quoted(trim(args[1])) &&
                upper(trim(args[1])) == "\"GOTO\"") {
                std::string r = trim(args[0]);
                obj = upper(r.substr(1, r.size() - 2));
                method = "GOTO";
                args = {args[2]};
            }
            if (method == "RUN" || method == "RUNC") {
            } else if (method == "ADD") {
                adds[obj].push_back({path, args});
            } else if (method == "GOTO") {
                if (!runners.count(obj) || args.size() != 1) continue;
                c.arg = arg(args[0]);
                // V^SET(x) earlier on the same line: what this goto goes to (the last one before it)
                if (c.arg.kind == Arg::Var) {
                    std::string key = upper(line.substr(0, a));
                    std::string want = c.arg.a + "^SET(";
                    size_t at = std::string::npos;
                    for (size_t k = key.find(want); k != std::string::npos; k = key.find(want, k + 1))
                        if (k == 0 || !nameChar(key[k - 1])) at = k;
                    if (at != std::string::npos) {
                        size_t open = at + want.size() - 1, close = closing(line, open);
                        if (close != std::string::npos && close < a) {
                            auto in = splitArgs(line.substr(open + 1, close - open - 1));
                            if (in.size() == 1) {
                                c.local = arg(in[0]);
                                c.hasLocal = true;
                            }
                        }
                    }
                }
                gotos.push_back(c);
            } else if (args.size() == 1) {
                c.arg = arg(args[0]);
                varSets[obj].push_back(c);
            } else if (args.size() == 2) {
                std::string k = trim(args[0]);
                if (!quoted(k)) continue;
                c.arg = arg(args[1]);
                storeSets[obj + "\t" + upper(k.substr(1, k.size() - 2))].push_back(c);
            }
        }
    }
}

// a line with the quotes round a code block taken off (@LOOP("{...}",0,N,1), @IF's "{...}"): the quoted
// names inside the block pair up as written
static std::string unblocked(const std::string& line) {
    std::string o;
    o.reserve(line.size());
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '"' && i + 1 < line.size() && line[i + 1] == '{') continue;
        if (line[i] == '"' && i > 0 && line[i - 1] == '}') continue;
        o += line[i];
    }
    return o;
}

std::set<NameTemplate> nameTemplates(const std::vector<std::string>& lines) {
    std::set<NameTemplate> out;
    for (const std::string& raw : lines) {
        const std::string line = unblocked(raw);
        // the quoted pieces of the line and what lies between them
        std::vector<std::pair<size_t, size_t>> q;  // open quote, close quote
        for (size_t a = line.find('"'); a != std::string::npos;) {
            size_t b = line.find('"', a + 1);
            if (b == std::string::npos) break;
            q.push_back({a, b});
            a = line.find('"', b + 1);
        }
        auto between = [&](size_t from, size_t to) { return trim(line.substr(from, to - from)); };
        for (size_t i = 0; i < q.size(); i++) {
            std::string pre = line.substr(q[i].first + 1, q[i].second - q[i].first - 1);
            // "PRE"+NAME then +"POST" or the end of the expression
            size_t after = q[i].second + 1;
            size_t plus = line.find_first_not_of(' ', after);
            if (plus == std::string::npos || line[plus] != '+') continue;
            size_t n0 = line.find_first_not_of(' ', plus + 1), n1 = n0;
            while (n1 < line.size() && nameChar(line[n1])) n1++;
            if (n0 == std::string::npos || n1 == n0) continue;
            // a structure's field (SITEM|NAME: ric's arcade loads ["ITEMS\"+SITEM|NAME+".ANN"])
            if (n1 + 1 < line.size() && line[n1] == '|' && nameChar(line[n1 + 1]))
                for (n1++; n1 < line.size() && nameChar(line[n1]);) n1++;
            size_t next = line.find_first_not_of(' ', n1);
            std::string post;
            if (next != std::string::npos && line[next] == '+' && i + 1 < q.size() && between(next + 1, q[i + 1].first).empty())
                post = line.substr(q[i + 1].first + 1, q[i + 1].second - q[i + 1].first - 1);
            else if (next != std::string::npos && line[next] == '+')
                continue;  // more parts than one variable
            if (pre.size() + post.size() >= 2) out.insert({pre, post});
        }
        // NAME+"POST" with nothing before it
        for (size_t i = 0; i < q.size(); i++) {
            size_t p = q[i].first;
            size_t b = p;
            while (b > 0 && line[b - 1] == ' ') b--;
            if (b == 0 || line[b - 1] != '+') continue;
            size_t e = b - 1;
            while (e > 0 && line[e - 1] == ' ') e--;
            size_t s = e;
            while (s > 0 && nameChar(line[s - 1])) s--;
            if (s == e) continue;
            size_t before = s;
            while (before > 0 && line[before - 1] == ' ') before--;
            if (before > 0 && (line[before - 1] == '+' || line[before - 1] == '"')) continue;
            std::string post = line.substr(q[i].first + 1, q[i].second - q[i].first - 1);
            if (post.size() >= 2 && post.find('.') != std::string::npos) out.insert({"", post});
        }
    }
    return out;
}

std::set<std::string> quotedWords(const std::vector<std::string>& lines) {
    std::set<std::string> out;
    for (const std::string& raw : lines) {
        const std::string line = unblocked(raw);
        for (size_t a = line.find('"'); a != std::string::npos;) {
            size_t b = line.find('"', a + 1);
            if (b == std::string::npos) break;
            std::string w = trim(line.substr(a + 1, b - a - 1));
            if (!w.empty()) out.insert(upper(w));
            a = line.find('"', b + 1);
        }
    }
    return out;
}

std::set<std::string> tableCells(const std::vector<std::string>& lines) {
    std::set<std::string> out;
    for (const std::string& line : lines) {
        size_t a = 0;
        for (;;) {
            size_t b = line.find('|', a);
            std::string c = trim(line.substr(a, b == std::string::npos ? std::string::npos : b - a));
            if (c.size() >= 2) out.insert(upper(c));
            if (b == std::string::npos) break;
            a = b + 1;
        }
    }
    return out;
}

Reach sceneReach(const ReachIndex& idx, const std::string& scene, const std::set<std::string>& scripts,
                 const std::set<std::string>& own) {
    Reach r;
    std::vector<std::string> later;  // found through a goto elsewhere: after the others
    bool near = true;
    std::set<std::string> seenNext, seenBad;
    std::string self = upper(scene);
    auto bad = [&](const std::string& s) {
        if (seenBad.insert(s).second) r.unresolved.push_back(s);
    };
    std::set<std::string> seenWatch;
    auto watch = [&](const std::string& w) {
        if (seenWatch.insert(w).second) r.watch.push_back(w);
    };
    std::set<std::string> seenBoard, seenNofile;
    // every value that named a scene or a board, found before or not
    size_t hits = 0;
    auto target = [&](const std::string& name, const std::string& via) {
        std::string t = name;
        auto st = idx.startWith.find(t);
        if (st != idx.startWith.end()) t = upper(st->second);
        if (!idx.scenes.count(t)) {
            if (idx.boards.count(t)) {
                hits++;
                if (seenBoard.insert(t).second) r.boards.push_back(t);
            } else if (seenNofile.insert(via + "\t" + name).second)
                r.nofile.push_back(via + ": \"" + name + "\" names no scene, episode or board");
            return;
        }
        hits++;
        if (t != self && seenNext.insert(t).second) (near ? r.next : later).push_back(t);
    };
    // what one argument can be, as far as the scene's scripts tell
    std::set<std::string> busy;
    auto scriptsSet = [&](const std::vector<ReachIndex::Call>& calls) {
        for (auto& c : calls)
            if (scripts.count(c.file)) return true;
        return false;
    };
    std::function<void(const ReachIndex::Arg&, const std::string&)> follow = [&](const ReachIndex::Arg& a,
                                                                                const std::string& via) {
        switch (a.kind) {
            case ReachIndex::Arg::Lit:
                target(a.a, via);
                return;
            case ReachIndex::Arg::Expr: {
                size_t hat = a.a.find('^'), bar = a.a.find('|');
                // ARR^GET(n): item n of what the scene's scripts ADD to it (an ADD of several from the start,
                // after a REMOVEALL: its n-th; an ADD of one: any)
                if (hat != std::string::npos && isName(a.a.substr(0, hat)) && upper(a.a.substr(hat + 1, 4)) == "GET(" &&
                    a.a.back() == ')') {
                    std::string arr = upper(a.a.substr(0, hat)), in = trim(a.a.substr(hat + 5, a.a.size() - hat - 6));
                    auto ad = idx.adds.find(arr);
                    std::string key = "#" + arr + "\t" + in;
                    // an index that is no number (a loop's _I_): any item
                    bool number = !in.empty() && std::all_of(in.begin(), in.end(), [](char c) { return std::isdigit((unsigned char)c); });
                    if (ad != idx.adds.end() && busy.insert(key).second) {
                        size_t n = number ? (size_t)std::atoi(in.c_str()) : 0;
                        int any = 0;
                        for (auto& [file, args] : ad->second) {
                            if (!scripts.count(file)) continue;
                            if (args.size() == 1 || !number) {
                                for (auto& x : args) {
                                    any++;
                                    follow(classify(x), via);
                                }
                            } else if (n < args.size()) {
                                any++;
                                follow(classify(args[n]), via);
                            }
                        }
                        busy.erase(key);
                        if (any) {
                            // what a save or a file LOADs into it the scripts do not say: read at run time too
                            watch("array " + arr);
                            return;
                        }
                    }
                }
                // OBJ^RUN(["PRE"+N], "GET"): the value of a variable whose name is built (riu's main menu goes to the
                // chapter a save holds: UFO^RUN(["VARLEVEL"+VARNR],"GET"), each VARLEVELn set by its chapter's scenes):
                // every variable of that name start, as a variable
                {
                    std::string u = upper(a.a);
                    size_t open = u.find("[\""), q2 = open == std::string::npos ? open : u.find('"', open + 2);
                    if (u.find("^RUN(") != std::string::npos && u.find("\"GET\"") != std::string::npos && q2 != std::string::npos &&
                        u.find('+', q2) != std::string::npos) {
                        std::string pre = u.substr(open + 2, q2 - open - 2);
                        int any = 0;
                        if (pre.size() >= 3)
                            for (auto it = idx.varSets.lower_bound(pre); it != idx.varSets.end() && it->first.compare(0, pre.size(), pre) == 0;
                                 ++it) {
                                ReachIndex::Arg v;
                                v.kind = ReachIndex::Arg::Var;
                                v.a = it->first;
                                any++;
                                follow(v, via);
                            }
                        if (any) return;
                    }
                }
                // A|B, a structure's field (ric's SOBJECT|SPARAM0, a row of the room's table): what a cell of the
                // game's tables names, a scene or a board (the rest of the cells name neither and are no target)
                if (bar != std::string::npos && isName(a.a.substr(0, bar)) && isName(a.a.substr(bar + 1))) {
                    int any = 0;
                    for (auto& c : idx.cells)
                        if (idx.scenes.count(c) || idx.boards.count(c) || idx.startWith.count(c)) {
                            any++;
                            target(c, via);
                        }
                    if (any) {
                        watch("field " + upper(a.a.substr(0, bar)) + " " + upper(a.a.substr(bar + 1)));
                        return;
                    }
                }
                // ["PRE"+X] or ["PRE"+X+"POST"]: a name built from a quoted start (and end) around a value: every
                // scene or board of that start and end, twelve at most (a goto to the level a number picks)
                {
                    std::string u = upper(a.a);
                    if (u.size() > 4 && u.compare(0, 2, "[\"") == 0 && u.back() == ']') {
                        size_t q = u.find('"', 2);
                        std::string pre = q == std::string::npos ? "" : u.substr(2, q - 2), post;
                        size_t lq = u.rfind('"');
                        if (lq != std::string::npos && lq > q) {
                            size_t fq = u.rfind('"', lq - 1);
                            if (fq != std::string::npos && fq > q) post = u.substr(fq + 1, lq - fq - 1);
                        }
                        std::vector<std::string> hit;
                        if (pre.size() >= 3 && isName(pre) && (post.empty() || isName(post)))
                            for (auto* set : {&idx.scenes, &idx.boards})
                                for (auto& n : *set)
                                    if (n.size() > pre.size() + post.size() && n.compare(0, pre.size(), pre) == 0 &&
                                        n.compare(n.size() - post.size(), post.size(), post) == 0)
                                        hit.push_back(n);
                        if (!hit.empty() && hit.size() <= 12) {
                            for (auto& n : hit) target(n, via);
                            return;
                        }
                    }
                }
                bad(via + ": " + a.a + " is built at run time");
                // what the page can read at run time: ARR^GET(n) an array's items, A|B a structure's field
                if (hat != std::string::npos && isName(a.a.substr(0, hat)) && upper(a.a.substr(hat + 1, 4)) == "GET(")
                    watch("array " + upper(a.a.substr(0, hat)));
                else if (bar != std::string::npos && isName(a.a.substr(0, bar)) && isName(a.a.substr(bar + 1)))
                    watch("field " + upper(a.a.substr(0, bar)) + " " + upper(a.a.substr(bar + 1)));
                return;
            }
            case ReachIndex::Arg::Param: {
                std::string key = "$" + a.b + "\t" + a.a;
                if (!busy.insert(key).second) return;
                size_t n = (size_t)std::atoi(a.b.c_str());
                auto it = idx.runs.find(a.a);
                int any = 0;
                if (it != idx.runs.end() && n >= 1)
                    for (auto& [file, args] : it->second) {
                        if (!scripts.count(file)) continue;
                        any++;
                        if (n > args.size()) {
                            bad(via + ": a RUN of " + a.a + " passes no $" + a.b);
                            continue;
                        }
                        ReachIndex::Arg x = classify(args[n - 1]);
                        // a $n passed on is the caller's own, which this file does not say
                        if (x.kind == ReachIndex::Arg::Param) {
                            bad(via + ": " + a.a + " is passed $" + x.b + " of a caller");
                            continue;
                        }
                        follow(x, via);
                    }
                if (!any) bad(via + ": no RUN of " + a.a + " in this scene's scripts gives $" + a.b);
                busy.erase(key);
                return;
            }
            case ReachIndex::Arg::Var:
            case ReachIndex::Arg::Store: {
                std::string key = a.kind == ReachIndex::Arg::Var ? a.a : a.a + "\t" + a.b;
                std::string what = a.kind == ReachIndex::Arg::Var ? a.a : a.a + "^GET(\"" + a.b + "\")";
                if (!busy.insert(key).second) return;
                auto& from = a.kind == ReachIndex::Arg::Var ? idx.varSets : idx.storeSets;
                auto it = from.find(key);
                int any = 0;
                size_t found = hits;
                if (it != from.end())
                    for (auto& c : it->second)
                        if (scripts.count(c.file)) {
                            any++;
                            follow(c.arg, via);
                        }
                // the sets here name no scene (riu's MENUGLOWNE only clears VARLEVEL1 .. 8 to "", each chapter's
                // scenes set them to themselves): the other scripts' values count as well
                bool none = hits == found;
                // none here (a value a save brings back: rikn's GSAVE SCENE_NAME of a slot): what the game's other
                // scripts set it to, every one, after the targets of the scene's own code
                if ((!any || none) && it != from.end()) {
                    bool wasNear = near, cleared = any > 0;
                    near = false;
                    for (auto& c : it->second) {
                        // past a clear here only the names the others give it as written (not their own temporaries)
                        if (cleared && c.arg.kind != ReachIndex::Arg::Lit) continue;
                        any++;
                        follow(c.arg, via);
                    }
                    near = wasNear;
                }
                if (!any) bad(via + ": " + what + " gets no value in this scene's scripts");
                // read at run time as well where the value is a save's (no set here, or only a clear here: riu's menu
                // goes to the scene VARLEVELn holds, which only a save of that chapter set)
                if (!any || none || !scriptsSet(it->second)) watch(a.kind == ReachIndex::Arg::Var ? "var " + a.a : "store " + a.a + " " + a.b);
                busy.erase(key);
                return;
            }
        }
    };
    // the scene's own code: a goto in its scripts, or in a behaviour they RUN
    auto ownCode = [&](const ReachIndex::Call& g) {
        if (own.count(g.file)) return true;
        auto it = idx.runs.find(g.owner);
        if (it != idx.runs.end())
            for (auto& run : it->second)
                if (own.count(run.first)) return true;
        return false;
    };
    for (int pass = 0; pass < 2; pass++)
        for (auto& g : idx.gotos) {
            if (!scripts.count(g.file) || ownCode(g) != (pass == 0)) continue;
            near = pass == 0;
            follow(g.hasLocal ? g.local : g.arg, g.text);
        }
    r.near = r.next.size();
    for (auto& g : idx.gotos) {
        if (!own.count(g.file) || g.arg.kind != ReachIndex::Arg::Lit) continue;
        auto in = idx.inits.find(g.file);
        if (in == idx.inits.end() || !in->second.count(g.owner)) continue;
        std::string t = g.arg.a;
        auto st = idx.startWith.find(t);
        if (st != idx.startWith.end()) t = upper(st->second);
        if (idx.scenes.count(t) && t != self && std::find(r.sure.begin(), r.sure.end(), t) == r.sure.end()) r.sure.push_back(t);
    }
    r.next.insert(r.next.end(), later.begin(), later.end());
    return r;
}

std::vector<std::string> initBoardVars(const std::vector<std::string>& lines) {
    // each object's code by name; what it runs: X^RUN( / X^RUNC( and the quoted names (@IF's branches)
    std::map<std::string, std::vector<const std::string*>> code;
    for (auto& l : lines) {
        size_t colon = l.find(':');
        if (colon == std::string::npos || !isName(l.substr(0, colon)) || upper(l.substr(colon + 1, 5)) != "CODE=") continue;
        code[upper(l.substr(0, colon))].push_back(&l);
    }
    std::vector<std::string> out, reached;
    std::set<std::string> seen = {"__INIT__"}, vars;
    std::vector<std::string> todo = {"__INIT__"};
    for (size_t i = 0; i < todo.size(); i++) {
        std::string o = todo[i];
        auto c = code.find(o);
        if (c == code.end()) continue;
        for (const std::string* lp : c->second) {
            const std::string line = upper(unblocked(*lp));
            reached.push_back(line);
            for (size_t h = line.find("^RUN"); h != std::string::npos; h = line.find("^RUN", h + 4)) {
                size_t a = h;
                while (a > 0 && nameChar(line[a - 1])) a--;
                std::string n = line.substr(a, h - a);
                if (!n.empty() && seen.insert(n).second) todo.push_back(n);
            }
            for (auto& w : quotedWords({*lp}))
                if (code.count(w) && seen.insert(w).second) todo.push_back(w);
            if (line.find("CNVLOADER^LOAD(") == std::string::npos) continue;
            // [NAME+".CNV"]
            for (size_t q = line.find("\".CNV\""); q != std::string::npos; q = line.find("\".CNV\"", q + 6)) {
                size_t p = q;
                while (p > 0 && line[p - 1] == ' ') p--;
                if (p == 0 || line[p - 1] != '+') continue;
                size_t e = p - 1;
                while (e > 0 && line[e - 1] == ' ') e--;
                size_t s = e;
                while (s > 0 && nameChar(line[s - 1])) s--;
                if (s == e || s == 0 || line[s - 1] != '[') continue;
                std::string v = line.substr(s, e - s);
                if (vars.insert(v).second) out.push_back(v);
            }
        }
    }
    // a variable the same code sets from a store, @STRING("V",STORE^GET("KEY")) or V^SET(STORE^GET("KEY")) (rikn's
    // ARCADE: SSCENE from GSAVE's ARCADE_SCENE_NAME, a local of its __INIT__ nothing else can read): "store STORE KEY",
    // what engine/peek.h reads before the scene exists
    for (auto& v : out) {
        const std::string pats[] = {"@STRING(\"" + v + "\",", v + "^SET("};
        for (auto& line : reached) {
            std::string got;
            for (auto& pat : pats) {
                size_t a = line.find(pat);
                if (a == std::string::npos) continue;
                a += pat.size();
                size_t h = line.find("^GET(\"", a);
                if (h == std::string::npos || h <= a || !isName(line.substr(a, h - a))) continue;
                size_t k = h + 6, e = line.find('"', k);
                if (e == std::string::npos || e + 1 >= line.size() || line[e + 1] != ')') continue;
                got = "store " + line.substr(a, h - a) + " " + line.substr(k, e - k);
                break;
            }
            if (!got.empty()) {
                v = got;
                break;
            }
        }
    }
    return out;
}

std::vector<InitLoad> initLoads(const std::vector<std::string>& lines) {
    // the code __INIT__ runs, as initBoardVars walks it
    std::map<std::string, std::vector<const std::string*>> code;
    for (auto& l : lines) {
        size_t colon = l.find(':');
        if (colon == std::string::npos || !isName(l.substr(0, colon)) || upper(l.substr(colon + 1, 5)) != "CODE=") continue;
        code[upper(l.substr(0, colon))].push_back(&l);
    }
    std::vector<InitLoad> out;
    std::set<std::string> seen = {"__INIT__"}, got;
    std::vector<std::string> todo = {"__INIT__"};
    for (size_t i = 0; i < todo.size(); i++) {
        auto c = code.find(todo[i]);
        if (c == code.end()) continue;
        for (const std::string* lp : c->second) {
            const std::string line = upper(unblocked(*lp));
            for (size_t h = line.find("^RUN"); h != std::string::npos; h = line.find("^RUN", h + 4)) {
                size_t a = h;
                while (a > 0 && nameChar(line[a - 1])) a--;
                std::string n = line.substr(a, h - a);
                if (!n.empty() && seen.insert(n).second) todo.push_back(n);
            }
            for (auto& w : quotedWords({*lp}))
                if (code.count(w) && seen.insert(w).second) todo.push_back(w);
            if (line.find("^LOAD(") == std::string::npos) continue;
            // [NAME+"POST"], POST a file's end (a dot in it), not a board (".CNV", initBoardVars)
            for (size_t q = line.find("+\""); q != std::string::npos; q = line.find("+\"", q + 2)) {
                size_t e = line.find('"', q + 2);
                if (e == std::string::npos || e + 1 >= line.size() || line[e + 1] != ']') continue;
                std::string post = line.substr(q + 2, e - q - 2);
                if (post.find('.') == std::string::npos || post == ".CNV") continue;
                size_t s = q;
                while (s > 0 && nameChar(line[s - 1])) s--;
                if (s == q || s == 0 || line[s - 1] != '[') continue;
                std::string v = line.substr(s, q - s);
                if (got.insert(v + "\t" + post).second) out.push_back({v, post});
            }
        }
    }
    return out;
}

}
