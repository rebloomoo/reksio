#include "script/methodids.h"

#include "platform/games.h"

#include <cstring>
#include <initializer_list>

namespace bloomoo::script {

namespace {
struct Row {
    const char* runner;
    int id;
    const char* name;
};

// every runner's prepareMthHashSet, both dlls (N / W): the ids it puts with each name. the W
// additions are in methodids_rikwa.cpp
const Row kRows[] = {
    {"Animo", 1, "SHOW"},
    {"Animo", 2, "HIDE"},
    {"Animo", 3, "PAUSE"},
    {"Animo", 4, "RESUME"},
    {"Animo", 5, "SETPOSITION"},
    {"Animo", 6, "MOVE"},
    {"Animo", 7, "LOAD"},
    {"Animo", 8, "CLEARCLIPPING"},
    {"Animo", 9, "SETCLIPPING"},
    {"Animo", 10, "PLAY"},
    {"Animo", 11, "SETFRAME"},
    {"Animo", 12, "STOP"},
    {"Animo", 13, "ISPLAYING"},
    {"Animo", 15, "GETPOSITIONX"},
    {"Animo", 16, "GETPOSITIONY"},
    {"Animo", 17, "GETWIDTH"},
    {"Animo", 18, "GETHEIGHT"},
    {"Animo", 19, "GETFRAME"},
    {"Animo", 20, "GETFRAMENAME"},
    {"Animo", 21, "GETFRAMENO"},
    {"Animo", 22, "GETEVENTNAME"},
    {"Animo", 23, "ISNEAR"},
    {"Animo", 24, "ISINSIDE"},
    {"Animo", 25, "PLAYRAND"},
    {"Animo", 26, "MONITORCOLLISION"},
    {"Animo", 27, "REMOVEMONITORCOLLISION"},
    {"Animo", 28, "SETFORWARD"},
    {"Animo", 29, "SETBACKWARD"},
    {"Animo", 30, "NEXTFRAME"},
    {"Animo", 31, "PREVFRAME"},
    {"Animo", 32, "SETPRIORITY"},
    {"Animo", 33, "GETALPHA"},
    {"Animo", 34, "GETPIXEL"},
    {"Animo", 35, "SETFPS"},
    {"Animo", 36, "MERGEALPHA"},
    {"Animo", 37, "INVALIDATE"},
    {"Animo", 38, "GETCURRFRAMEPOSX"},
    {"Animo", 39, "GETCURRFRAMEPOSY"},
    {"Animo", 40, "GETCENTERX"},
    {"Animo", 41, "GETCENTERY"},
    {"Animo", 42, "GETNOE"},
    {"Animo", 43, "GETNOF"},
    {"Animo", 44, "GETNOFINEVENT"},
    {"Animo", 45, "GETMAXWIDTH"},
    {"Animo", 46, "GETMAXHEIGHT"},
    {"Animo", 47, "ISVISIBLE"},
    {"Animo", 48, "GETCFRAMEINEVENT"},
    {"Animo", 49, "SETASBUTTON"},
    {"Animo", 50, "SETONFF"},
    {"Animo", 51, "SETOPACITY"},
    {"Animo", 52, "SETVOLUME"},
    {"Animo", 53, "SETPAN"},
    {"Animo", 54, "SETFREQ"},
    {"Animo", 55, "SETANCHOR"},
    {"Animo", 56, "SETFRAMENAME"},
    {"Animo", 57, "GETPRIORITY"},
    {"Animo", 58, "FLIPH"},
    {"Animo", 59, "FLIPV"},
    {"Animo", 60, "RESETFLIPS"},
    {"Animo", 61, "DRAWONTO"},
    {"Animo", 62, "PLAYREVERSE"},
    {"Animo", 63, "NPLAY"},
    {"Animo", 64, "ISAT"},
    {"Animo", 65, "GETOPACITY"},
    {"Animo", 66, "GETANCHOR"},
    {"Animo", 67, "GETEVENTNUMBER"},
    {"Animo", 68, "GETFPS"},
    {"Animo", 69, "REPLACECOLOR"},
    {"Animo", 70, "GETENDX"},
    {"Animo", 71, "GETENDY"},
    {"Application", 1, "EXIT"},
    {"Application", 2, "RESTART"},
    {"Application", 3, "GOTO"},
    {"Application", 4, "SETLANGUAGE"},
    {"Application", 5, "GETLANGUAGE"},
    {"Application", 6, "PRINT"},
    {"Application", 7, "ENABLEMUSIC"},
    {"Application", 8, "DISABLEMUSIC"},
    {"Application", 9, "RUN"},
    {"Application", 10, "STOREBINARY"},
    {"Application", 11, "RUNENV"},
    {"Application", 12, "EXISTSENV"},
    {"Application", 15, "STARTDRAGGINGWINDOW"},
    {"Application", 16, "STOPDRAGGINGWINDOW"},
    {"Application", 17, "RELOAD"},
    {"Application", 18, "GETPLAYER"},
    {"Array", 1, "ADD"},
    {"Array", 2, "GETSIZE"},
    {"Array", 3, "INSERTAT"},
    {"Array", 4, "REMOVEAT"},
    {"Array", 5, "CHANGEAT"},
    {"Array", 6, "REMOVEALL"},
    {"Array", 7, "GET"},
    {"Array", 8, "REMOVE"},
    {"Array", 9, "FIND"},
    {"Array", 10, "CONTAINS"},
    {"Array", 11, "SAVEINI"},
    {"Array", 12, "LOADINI"},
    {"Array", 13, "PREV"},
    {"Array", 14, "NEXT"},
    {"Array", 15, "ADDCLONES"},
    {"Array", 16, "RESETMARKER"},
    {"Array", 17, "GETMARKERPOS"},
    {"Array", 18, "SETMARKERPOS"},
    {"Array", 19, "SUM"},
    {"Array", 20, "SUMA"},
    {"Array", 21, "SUB"},
    {"Array", 22, "SUBA"},
    {"Array", 23, "MUL"},
    {"Array", 24, "MULA"},
    {"Array", 25, "DIV"},
    {"Array", 32, "DIVA"},
    {"Array", 33, "MIN"},
    {"Array", 34, "MAX"},
    {"Array", 35, "GETSUMVALUE"},
    {"Array", 36, "SORT"},
    {"Array", 37, "LOAD"},
    {"Array", 38, "SAVE"},
    {"Array", 39, "REVERSEFIND"},
    {"Array", 40, "MULAT"},
    {"Array", 41, "DIVAT"},
    {"Array", 42, "ADDAT"},
    {"Array", 43, "SUBAT"},
    {"Array", 44, "MODAT"},
    {"Array", 45, "CLAMPAT"},
    {"Array", 46, "DIR"},
    {"Array", 47, "COMPARE"},
    {"Array", 48, "SENDONCHANGE"},
    {"Array", 49, "SHIFTLEFT"},
    {"Array", 50, "SHIFTRIGHT"},
    {"Array", 51, "ROTATELEFT"},
    {"Array", 52, "ROTATERIGHT"},
    {"Array", 53, "SWAP"},
    {"Array", 54, "FINDALL"},
    {"Array", 55, "SORTMANY"},
    {"Array", 56, "MAXD"},
    {"Array", 57, "MIND"},
    {"Array", 58, "COPYTO"},
    {"Array", 59, "FILL"},
    {"Array", 60, "RANDOMFILL"},
    {"BasicCondition", 1, "CHECK"},
    {"BasicCondition", 2, "BREAK"},
    {"BasicCondition", 3, "ONE_BREAK"},
    {"Behaviour", 1, "RUN"},
    {"Behaviour", 2, "RUNC"},
    {"Behaviour", 3, "RUNLOOPED"},
    {"Behaviour", 4, "BREAK"},
    {"Behaviour", 5, "ENABLE"},
    {"Behaviour", 6, "DISABLE"},
    {"Button", 1, "SETRECT"},
    {"Button", 2, "ENABLE"},
    {"Button", 3, "DISABLE"},
    {"Button", 4, "ENABLEDRAGGING"},
    {"Button", 5, "DISABLEDRAGGING"},
    {"Button", 6, "DISABLEBUTVISIBLE"},
    {"Button", 7, "ACCENT"},
    {"Button", 8, "SETSTD"},
    {"Button", 9, "SETONMOVE"},
    {"Button", 10, "SETONCLICK"},
    {"Button", 11, "SETPRIORITY"},
    {"Button", 12, "GETPRIORITY"},
    {"Button", 13, "GETSTD"},
    {"Button", 14, "GETONMOVE"},
    {"Button", 15, "GETONCLICK"},
    {"Button", 16, "SYN"},
    {"CNVLoader", 1, "LOAD"},
    {"CNVLoader", 2, "RELEASE"},
    {"CanvasObserver", 1, "REFRESH"},
    {"CanvasObserver", 2, "ADD"},
    {"CanvasObserver", 3, "REMOVE"},
    {"CanvasObserver", 4, "SETBACKGROUND"},
    {"CanvasObserver", 5, "GETGRAPHICSAT"},
    {"CanvasObserver", 6, "MOVEBKG"},
    {"CanvasObserver", 7, "SETBKGPOS"},
    {"CanvasObserver", 8, "SAVE"},
    {"CanvasObserver", 9, "ENABLENOTIFY"},
    {"CanvasObserver", 10, "REDRAW"},
    {"CanvasObserver", 11, "GETBPP"},
    {"CanvasObserver", 12, "PASTE"},
    {"CanvasObserver", 13, "GETGRAPHICSAT2"},
    {"Canvas", 1, "ADD"},
    {"Canvas", 2, "REMOVE"},
    {"Canvas", 3, "SHOW"},
    {"Canvas", 4, "HIDE"},
    {"Canvas", 5, "SETPRIORITY"},
    {"Canvas", 6, "SETPOSITION"},
    {"Canvas", 7, "MOVE"},
    {"Canvas", 8, "CLEAR"},
    {"Canvas", 9, "CAPTURE"},
    {"Canvas", 10, "SETOPACITY"},
    {"Canvas", 11, "SETASBUTTON"},
    {"Canvas", 12, "ERASE"},
    {"Canvas", 13, "DRAW"},
    {"Canvas", 14, "SAVE"},
    {"Canvas", 15, "GETPOSITIONX"},
    {"Canvas", 16, "GETPOSITIONY"},
    {"Canvas", 17, "GETWIDTH"},
    {"Canvas", 18, "GETHEIGHT"},
    {"Canvas", 19, "GETNUMVISIBLEPIXELS"},
    {"Canvas", 20, "RECREATE"},
    {"Class", 1, "NEW"},
    {"Class", 2, "DELETE"},
    {"Database", 1, "ADD"},
    {"Database", 2, "REMOVE"},
    {"Database", 3, "LOAD"},
    {"Database", 4, "SAVE"},
    {"Database", 5, "REMOVEALL"},
    {"Database", 6, "FIND"},
    {"Database", 7, "SELECT"},
    {"Database", 8, "NEXT"},
    {"Database", 9, "PREV"},
    {"Database", 10, "GETROWSNO"},
    {"Database", 11, "REMOVEAT"},
    {"Database", 12, "INSERTAT"},
    {"Database", 13, "GETCURSORPOS"},
    {"Dialog", 1, "SHOW"},
    {"Dialog", 2, "HIDE"},
    {"Dialog", 3, "SETBACKGROUND"},
    {"Dialog", 4, "ADD"},
    {"EditBox", 1, "SETTEXT"},
    {"EditBox", 2, "GETTEXT"},
    {"EditBox", 3, "ACTIVE"},
    {"EditBox", 4, "DEACTIVE"},
    {"EditBox", 5, "ENABLE"},
    {"EditBox", 6, "DISABLE"},
    {"EditBox", 7, "ADDTEXT"},
    {"EditBox", 8, "MOVE"},
    {"EditBox", 9, "SETPOSITION"},
    {"EditBox", 10, "SETPRIORITY"},
    {"EditBox", 11, "SETCURSORPOS"},
    {"EditBox", 12, "SETRECT"},
    {"EditBox", 13, "SETCOLOR"},
    {"EditBox", 14, "SETREADONLY"},
    {"EditBox", 15, "ENABLENL"},
    {"Episode", 1, "NEXT"},
    {"Episode", 2, "PREV"},
    {"Episode", 3, "BACK"},
    {"Episode", 4, "RESTART"},
    {"Episode", 5, "GOTO"},
    {"Episode", 6, "GETLATESTSCENE"},
    {"Episode", 7, "GETCURRENTSCENE"},
    {"Font", 1, "SETCOLOR"},
    {"Font", 2, "SETSTYLE"},
    {"Font", 3, "SETFAMILY"},
    {"Font", 4, "SETSIZE"},
    {"Font", 5, "GETHEIGHT"},
    {"GrBuffer", 1, "CREATE"},
    {"GrBuffer", 2, "DRAW"},
    {"GrBuffer", 3, "UNDO"},
    {"GrBuffer", 4, "FLUSH"},
    {"GrBuffer", 5, "FLUSHALL"},
    {"GrBuffer", 6, "FINDAT"},
    {"Groupped", 1, "ADD"},
    {"Groupped", 2, "REMOVE"},
    {"Groupped", 3, "REMOVEALL"},
    {"Groupped", 4, "GETSIZE"},
    {"Groupped", 5, "GETNAME"},
    {"Groupped", 6, "PREV"},
    {"Groupped", 7, "NEXT"},
    {"Groupped", 8, "ADDCLONES"},
    {"Groupped", 9, "RESETMARKER"},
    {"Groupped", 10, "GETMARKERPOS"},
    {"Groupped", 11, "SETMARKERPOS"},
    {"Groupped", 12, "CLONE"},
    {"Groupped", 13, "GETCLONEINDEX"},
    {"Groupped", 14, "GETNAMEATMARKER"},
    {"Groupped", 15, "CONTAINS"},
    {"Image", 1, "SHOW"},
    {"Image", 2, "HIDE"},
    {"Image", 5, "SETPOSITION"},
    {"Image", 6, "MOVE"},
    {"Image", 7, "LOAD"},
    {"Image", 8, "CLEARCLIPPING"},
    {"Image", 9, "SETCLIPPING"},
    {"Image", 15, "GETPOSITIONX"},
    {"Image", 16, "GETPOSITIONY"},
    {"Image", 17, "GETWIDTH"},
    {"Image", 18, "GETHEIGHT"},
    {"Image", 23, "ISNEAR"},
    {"Image", 24, "ISINSIDE"},
    {"Image", 26, "MONITORCOLLISION"},
    {"Image", 27, "REMOVEMONITORCOLLISION"},
    {"Image", 28, "SETSCALEFACTOR"},
    {"Image", 32, "SETPRIORITY"},
    {"Image", 33, "GETALPHA"},
    {"Image", 34, "GETPIXEL"},
    {"Image", 36, "MERGEALPHA"},
    {"Image", 37, "INVALIDATE"},
    {"Image", 40, "GETCENTERX"},
    {"Image", 41, "GETCENTERY"},
    {"Image", 48, "ISVISIBLE"},
    {"Image", 49, "LINK"},
    {"Image", 50, "SETASBUTTON"},
    {"Image", 51, "SETOPACITY"},
    {"Image", 52, "SAVE"},
    {"Image", 53, "SETANCHOR"},
    {"Image", 54, "FLIPH"},
    {"Image", 55, "FLIPV"},
    {"Image", 56, "RESETFLIPS"},
    {"Image", 57, "DRAWONTO"},
    {"Image", 58, "RESETPOSITION"},
    {"Image", 59, "SETRESETPOSITION"},
    {"Image", 63, "ISAT"},
    {"Image", 64, "GETOPACITY"},
    {"Image", 65, "GETSLIDECOMPS"},
    {"Image", 66, "GETCOLORAT"},
    {"Image", 67, "GETCOLORRAT"},
    {"Image", 68, "GETCOLORGAT"},
    {"Image", 69, "GETCOLORBAT"},
    {"Image", 70, "MERGEALPHA2"},
    {"Image", 71, "REPLACECOLOR"},
    {"Image", 72, "GETPRIORITY"},
    {"Internet", 1, "GET"},
    {"Internet", 2, "EXTRACT"},
    {"Internet", 3, "GETPROGRESS"},
    {"Joystick", 1, "GETBUTTONSTATE"},
    {"Joystick", 2, "GETPOSITION"},
    {"Joystick", 3, "ISLEFT"},
    {"Joystick", 4, "ISRIGHT"},
    {"Keyboard", 1, "ENABLE"},
    {"Keyboard", 2, "DISABLE"},
    {"Keyboard", 3, "SETAUTOREPEAT"},
    {"Keyboard", 4, "ISKEYDOWN"},
    {"Keyboard", 6, "GETLATESTKEY"},
    {"Keyboard", 7, "ISENABLED"},
    {"Keyboard", 8, "GETLATESTKEYS"},
    {"Mouse", 1, "SHOW"},
    {"Mouse", 2, "HIDE"},
    {"Mouse", 3, "ENABLE"},
    {"Mouse", 4, "DISABLE"},
    {"Mouse", 5, "GETPOSX"},
    {"Mouse", 6, "GETPOSY"},
    {"Mouse", 7, "GETLASTCLICKPOSX"},
    {"Mouse", 8, "GETLASTCLICKPOSY"},
    {"Mouse", 9, "SET"},
    {"Mouse", 10, "SETPOSITION"},
    {"Mouse", 11, "MOVE"},
    {"Mouse", 12, "CLICK"},
    {"Mouse", 13, "ENABLESIGNAL"},
    {"Mouse", 14, "DISABLESIGNAL"},
    {"Mouse", 15, "MOUSERELEASE"},
    {"Mouse", 16, "SETCLIPRECT"},
    {"Mouse", 17, "LOCKACTIVECURSOR"},
    {"Mouse", 18, "ISLBUTTONDOWN"},
    {"Mouse", 19, "ISRBUTTONDOWN"},
    {"Mouse", 20, "SETACTIVERECT"},
    {"Movie", 1, "LOAD"},
    {"Movie", 2, "SETPOSITION"},
    {"Movie", 3, "PLAY"},
    {"Movie", 4, "STOP"},
    {"Movie", 5, "SETLOOP"},
    {"Movie", 6, "SEEK"},
    {"Movie", 7, "ISPLAYING"},
    {"Movie", 8, "PAUSE"},
    {"Movie", 9, "RESUME"},
    {"MultiArray", 1, "SET"},
    {"MultiArray", 2, "GET"},
    {"MultiArray", 3, "GETSIZE"},
    {"MultiArray", 4, "COUNT"},
    {"MultiArray", 5, "LOAD"},
    {"MultiArray", 6, "SAVE"},
    {"MultiArray", 7, "SAFEGET"},
    {"NetClient", 1, "CONNECT"},
    {"NetClient", 2, "DISCONNECT"},
    {"NetClient", 3, "ISCONNECTED"},
    {"NetPeer", 257, "SENDCMD"},
    {"NetPeer", 258, "SENDVARIABLE"},
    {"NetPeer", 259, "SENDTEXT"},
    {"NetPeer", 260, "SENDBEHAVIOUR"},
    {"NetPeer", 261, "GETLATESTTEXT"},
    {"NetServer", 1, "START"},
    {"NetServer", 2, "STOP"},
    {"NetServer", 3, "ISSTARTED"},
    {"NetServer", 4, "GETLOGGEDPLAYERNAME"},
    {"NetServer", 5, "GETPLAYERSNO"},
    {"NetServer", 6, "GETPLAYERNAME"},
    {"Path", 1, "ADD"},
    {"Path", 3, "GETSIZE"},
    {"Path", 2, "GETNODE"},
    {"Path", 4, "SETPROPERTY"},
    {"Path", 5, "GETPROPERTY"},
    {"Pattern", 1, "ADD"},
    {"Pattern", 2, "SETGRID"},
    {"Pattern", 3, "MOVE"},
    {"Pattern", 4, "GETGRAPHICSAT"},
    {"Pattern", 5, "REMOVE"},
    {"Pattern", 6, "GETALIASAT"},
    {"Pattern", 7, "GETINFOAT"},
    {"Pattern", 8, "GETALIASINFO"},
    {"Pattern", 9, "GETCELLCORD"},
    {"Pattern", 10, "GETALIASATCELL"},
    {"Pattern", 11, "SETPOSITION"},
    {"Quene", 1, "PUSH"},
    {"Quene", 2, "POP"},
    {"Quene", 3, "GETSIZE"},
    {"Quene", 4, "ISEMPTY"},
    {"Rand", 1, "GET"},
    {"Rand", 2, "GETPLENTY"},
    {"Runner", 96, "SEND"},
    {"Runner", 97, "ADDTOGROUP"},
    {"Runner", 98, "ADDTOARRAY"},
    {"Runner", 99, "GETNAME"},
    {"Runner", 100, "CLONE"},
    {"Runner", 101, "ADDBEHAVIOUR"},
    {"Runner", 102, "GETCLONEINDEX"},
    {"Runner", 103, "MSGBOX"},
    {"Runner", 104, "RESETCLONES"},
    {"Runner", 105, "REMOVEBEHAVIOUR"},
    {"Runner", 106, "GETCLONESNO"},
    {"Runner", 107, "REMOVEALLBEHAVIOURS"},
    {"Runner", 108, "REMOVEBEHAVIOURFORCE"},
    {"Runner", 109, "OVERIDESIGNALS"},
    {"Scene", 1, "STARTMUSIC"},
    {"Scene", 2, "STOPMUSIC"},
    {"Scene", 3, "GETDRAGGEDNAME"},
    {"Scene", 4, "GETPLAYINGSEQ"},
    {"Scene", 5, "RUN"},
    {"Scene", 6, "RUNCLONES"},
    {"Scene", 7, "CREATEOBJECT"},
    {"Scene", 8, "REMOVE"},
    {"Scene", 9, "REMOVECLONES"},
    {"Scene", 16, "SETMUSICVOLUME"},
    {"Scene", 17, "GETMUSICVOLUME"},
    {"Scene", 18, "SETMUSICPAN"},
    {"Scene", 19, "SETMUSICFREQ"},
    {"Scene", 20, "PAUSE"},
    {"Scene", 21, "RESUME"},
    {"Scene", 22, "SETMINHSPRIORITY"},
    {"Scene", 23, "SETMAXHSPRIORITY"},
    {"Scene", 24, "GETELEMENTSNO"},
    {"Scene", 25, "TOTIME"},
    {"Scene", 26, "ISPAUSED"},
    {"Scene", 27, "GETPLAYINGANIMO"},
    {"Scene", 28, "RESUMEONLY"},
    {"Scene", 29, "GETMINHSPRIORITY"},
    {"Scene", 30, "GETMAXHSPRIORITY"},
    {"Scene", 31, "GETRUNNINGTIMER"},
    {"Scene", 32, "GETOBJECTS"},
    {"Scene", 33, "RESUMESEQONLY"},
    {"Scroll", 1, "ADD"},
    {"Scroll", 2, "REMOVE"},
    {"Scroll", 3, "SCROLLUP"},
    {"Scroll", 4, "SCROLLDOWN"},
    {"Scroll", 5, "SCROLLLEFT"},
    {"Scroll", 6, "SCROLLRIGHT"},
    {"Scroll", 7, "SETVIEWPORT"},
    {"Scroll", 8, "MOVEVIEWPORT"},
    {"Scroll", 9, "MOVE"},
    {"Scroll", 10, "INVALIDATE"},
    {"Sequence", 1, "PLAY"},
    {"Sequence", 2, "STOP"},
    {"Sequence", 3, "PAUSE"},
    {"Sequence", 4, "RESUME"},
    {"Sequence", 5, "SHOW"},
    {"Sequence", 6, "HIDE"},
    {"Sequence", 7, "ISPLAYING"},
    {"Sequence", 8, "SETVOLUME"},
    {"Sequence", 9, "SETPAN"},
    {"Sequence", 10, "SETFREQ"},
    {"Sequence", 11, "GETEVENTNAME"},
    {"Sequence", 12, "GETPLAYING"},
    {"Sound", 1, "PLAY"},
    {"Sound", 2, "STOP"},
    {"Sound", 3, "PAUSE"},
    {"Sound", 4, "RESUME"},
    {"Sound", 7, "LOAD"},
    {"Sound", 8, "SETVOLUME"},
    {"Sound", 9, "SETPAN"},
    {"Sound", 10, "SETFREQ"},
    {"Sound", 11, "ISPLAYING"},
    {"Structure", 1, "SET"},
    {"Structure", 2, "SETFIELD"},
    {"Structure", 3, "GETFIELD"},
    {"System", 1, "GETDATE"},
    {"System", 2, "GETDATESTRING"},
    {"System", 3, "GETDAY"},
    {"System", 4, "GETDAYOFWEEK"},
    {"System", 5, "GETDAYOFWEEKSTRING"},
    {"System", 6, "GETMONTH"},
    {"System", 7, "GETMONTHSTRING"},
    {"System", 8, "GETYEAR"},
    {"System", 9, "GETTIMESTRING"},
    {"System", 10, "GETHOUR"},
    {"System", 11, "GETMINUTES"},
    {"System", 12, "GETSECONDS"},
    {"System", 13, "GETSYSTEMTIME"},
    {"System", 14, "GETMHZ"},
    {"System", 15, "DELAY"},
    {"System", 16, "COPYFILE"},
    {"System", 17, "MINIMIZE"},
    {"System", 18, "ISCMDLINEPARAMETER"},
    {"System", 19, "GETCMDLINEPARAMETER"},
    {"System", 20, "INSTALL"},
    {"System", 21, "UNINSTALL"},
    {"System", 22, "GETUSERNAME"},
    {"System", 23, "GETFOLDERLOCATION"},
    {"System", 24, "GETCOMMANDLINE"},
    {"System", 25, "ISFILEEXIST"},
    {"System", 32, "CREATEDIR"},
    {"Text", 1, "SETTEXT"},
    {"Text", 2, "SETJUSTIFY"},
    {"Text", 3, "SHOW"},
    {"Text", 4, "HIDE"},
    {"Text", 5, "SETPOSITION"},
    {"Text", 6, "MOVE"},
    {"Text", 7, "LOAD"},
    {"Text", 8, "CLEARCLIPPING"},
    {"Text", 9, "SETCLIPPING"},
    {"Text", 10, "GETPOSITIONX"},
    {"Text", 11, "GETPOSITIONY"},
    {"Text", 12, "GETWIDTH"},
    {"Text", 13, "GETHEIGHT"},
    {"Text", 14, "ISNEAR"},
    {"Text", 15, "SETPRIORITY"},
    {"Text", 16, "SETCOLOR"},
    {"Text", 17, "DRAWONTO"},
    {"Text", 18, "SETRECT"},
    {"Text", 19, "SETTEXTDOUBLE"},
    {"Text", 20, "SETOPACITY"},
    {"Text", 21, "SETFONT"},
    {"Text", 22, "GETWORDAT"},
    {"Text", 23, "GETWORDATXY"},
    {"Text", 24, "GETWORDPOSX"},
    {"Text", 25, "GETWORDPOSY"},
    {"Text", 26, "SEARCH"},
    {"Text", 27, "SETWORDCOLOR"},
    {"Text", 28, "INVALIDATE"},
    {"Text", 29, "GETWORDWIDTH"},
    {"Text", 30, "GETNUMWORDS"},
    {"Timer", 1, "ENABLE"},
    {"Timer", 2, "DISABLE"},
    {"Timer", 3, "PAUSE"},
    {"Timer", 4, "RESUME"},
    {"Timer", 5, "GETTICKS"},
    {"Timer", 6, "RESET"},
    {"Timer", 7, "SET"},
    {"Timer", 8, "SETELAPSE"},
    {"Variable", 1, "SET"},
    {"Variable", 2, "SWITCH"},
    {"Variable", 3, "CLEAR"},
    {"Variable", 4, "INC"},
    {"Variable", 5, "DEC"},
    {"Variable", 6, "ADD"},
    {"Variable", 7, "MUL"},
    {"Variable", 8, "RESETINI"},
    {"Variable", 9, "SETDEFAULT"},
    {"Variable", 10, "SUB"},
    {"Variable", 11, "DIV"},
    {"Variable", 12, "MOD"},
    {"Variable", 13, "ABS"},
    {"Variable", 14, "AND"},
    {"Variable", 15, "OR"},
    {"Variable", 16, "NOT"},
    {"Variable", 17, "XOR"},
    {"Variable", 18, "POWER"},
    {"Variable", 20, "SQRT"},
    {"Variable", 21, "CLAMP"},
    {"Variable", 22, "LENGTH"},
    {"Variable", 23, "ARCTAN"},
    {"Variable", 24, "GET"},
    {"Variable", 25, "MINA"},
    {"Variable", 26, "MAXA"},
    {"Variable", 27, "ARCTANEX"},
    {"Variable", 28, "SINUS"},
    {"Variable", 29, "COSINUS"},
    {"Variable", 30, "UPPER"},
    {"Variable", 31, "FIND"},
    {"Variable", 32, "CUT"},
    {"Variable", 33, "REPLACEAT"},
    {"Variable", 34, "INSERTAT"},
    {"Variable", 35, "REPLACE"},
    {"Variable", 36, "ROUND"},
    {"Variable", 37, "ISUPPERLETTER"},
    {"Variable", 38, "SGN"},
    {"Variable", 39, "COPYFILE"},
    {"Variable", 40, "RANDOM"},
    {"Variable", 41, "LOG"},
    {"Variable", 48, "LOWER"},
    {"Vector", 1, "ADD"},
    {"Vector", 2, "GET"},
    {"Vector", 3, "GETSIZE"},
    {"Vector", 4, "VMUL"},
    {"Vector", 5, "SMUL"},
    {"Vector", 6, "MUL"},
    {"Vector", 7, "LEN"},
    {"Vector", 8, "NORMALIZE"},
    {"Vector", 9, "REFLECT"},
    {"Vector", 10, "EXPAND"},
    {"Vector", 11, "SET"},
    {"Vector", 12, "ASSIGN"},
    {"Vector", 13, "SUB"},
    {"Vector", 14, "NEG"},
    {"VirtualGraphicsObject", 1, "SHOW"},
    {"VirtualGraphicsObject", 2, "HIDE"},
    {"VirtualGraphicsObject", 3, "SETPOSITION"},
    {"VirtualGraphicsObject", 4, "MOVE"},
    {"VirtualGraphicsObject", 5, "SETSOURCE"},
    {"VirtualGraphicsObject", 6, "SETMASK"},
    {"VirtualGraphicsObject", 7, "CLEARCLIPPING"},
    {"VirtualGraphicsObject", 8, "SETCLIPPING"},
    {"VirtualGraphicsObject", 9, "GETPOSITIONX"},
    {"VirtualGraphicsObject", 10, "GETPOSITIONY"},
    {"VirtualGraphicsObject", 11, "GETWIDTH"},
    {"VirtualGraphicsObject", 12, "GETHEIGHT"},
    {"VirtualGraphicsObject", 13, "ISNEAR"},
    {"VirtualGraphicsObject", 14, "ISINSIDE"},
    {"VirtualGraphicsObject", 15, "MONITORCOLLISION"},
    {"VirtualGraphicsObject", 16, "REMOVEMONITORCOLLISION"},
    {"VirtualGraphicsObject", 17, "SETPRIORITY"},
    {"VirtualGraphicsObject", 18, "INVALIDATE"},
    {"VirtualGraphicsObject", 19, "ISVISIBLE"},
    {"VirtualGraphicsObject", 20, "SETASBUTTON"},
};

// every runner's run(int) (N bodies; W's, its tsv pair, the same cases but where `w` adds): the
// ids its switch or its tests take, and where any other id goes: "Runner" CMC_Runner::run
// N 0x1007ee90 (W 0x1007f320, ids 0x60..0x6d, else null), "NetPeer" CMC_NetPeer_Runner::run
// N 0x100e6360 (0x101..0x105, else CMC_Runner::run), "" nothing (null). read from the decompiles
// of both dlls
struct RunRow {
    const char* runner;
    unsigned n, w;  // the run(int) bodies, N and W
    const char* fallback;
    std::initializer_list<int> cases;
    std::initializer_list<int> w_cases;  // W's cases N does not have
};
const RunRow kRuns[] = {
    {"Animo", 0x10036060, 0x10036490, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71}, {72}},
    {"Application", 0x100396d0, 0x10039b20, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 18}, {}},
    {"Array", 0x1003fad0, 0x1003ff20, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60}, {}},
    {"BasicCondition", 0x100405b0, 0x10040a00, "", {1, 2, 3}, {}},
    {"Behaviour", 0x10045590, 0x100459e0, "Runner", {1, 2, 3, 4, 5, 6}, {}},
    {"Button", 0x10048ec0, 0x10049310, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}, {}},
    {"CNVLoader", 0x1004ee90, 0x1004f310, "Runner", {1, 2}, {}},
    {"Canvas", 0x1004b6f0, 0x1004bb50, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20}, {}},
    {"CanvasObserver", 0x1004cde0, 0x1004d260, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13}, {}},
    {"Class", 0x1004e630, 0x1004eab0, "", {1, 2}, {}},
    {"Database", 0x10051650, 0x10051ad0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13}, {}},
    {"Dialog", 0x100524c0, 0x10052940, "Runner", {1, 2, 3, 4}, {}},
    {"EditBox", 0x10058600, 0x10058a80, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}, {}},
    {"Episode", 0x10059480, 0x10059900, "Runner", {1, 2, 3, 4, 5, 6, 7}, {}},
    {"Font", 0x1005ebc0, 0x1005f040, "Runner", {1, 2, 3, 4}, {}},
    {"GrBuffer", 0x10060520, 0x100609a0, "", {1, 2, 3, 4, 5, 6}, {}},
    {"Groupped", 0x10061f60, 0x100623e0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}, {}},
    {"Image", 0x10067a50, 0x10067ee0, "Runner", {1, 2, 5, 6, 7, 8, 9, 15, 16, 17, 18, 23, 24, 26, 27, 32, 33, 34, 36, 37, 40, 41, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72}, {}},
    {"Internet", 0x10069960, 0x10069df0, "Runner", {1, 2, 3}, {}},
    {"Joystick", 0x1006a6c0, 0x1006ab50, "Runner", {1, 2, 3, 4}, {}},
    {"Keyboard", 0x1006c0c0, 0x1006c550, "Runner", {1, 2, 3, 4, 6, 7, 8}, {}},
    {"Mouse", 0x1006e870, 0x1006ed00, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20}, {}},
    {"Movie", 0x1006f880, 0x1006fd10, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9}, {}},
    {"MultiArray", 0x10070e30, 0x100712c0, "Runner", {1, 2, 3, 4, 5, 6, 7}, {}},
    {"NetClient", 0x10074390, 0x10074820, "NetPeer", {1, 2, 3}, {}},
    {"NetPeer", 0x100e6360, 0x100e63e0, "Runner", {257, 258, 259, 260, 261}, {}},
    {"NetServer", 0x100756c0, 0x10075b50, "NetPeer", {1, 2, 3, 4, 5, 6}, {}},
    {"Path", 0x1007c520, 0x1007c9b0, "Runner", {1, 2, 3, 4, 5}, {}},
    {"Pattern", 0x1007b840, 0x1007bcd0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {}},
    {"Quene", 0x1007d0e0, 0x1007d570, "Runner", {1, 2, 3, 4}, {}},
    {"Rand", 0x1007d7a0, 0x1007dc30, "Runner", {1, 2}, {}},
    {"Runner", 0x1007ee90, 0x1007f320, "", {96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109}, {}},
    {"Scene", 0x10085f10, 0x100863a0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33}, {}},
    {"Scroll", 0x100887c0, 0x10088c50, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, {}},
    {"Sequence", 0x1008a460, 0x1008a8f0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}, {}},
    {"Sound", 0x1008b1b0, 0x1008b640, "Runner", {1, 2, 3, 4, 7, 8, 9, 10, 11}, {}},
    {"Structure", 0x10091990, 0x10091e20, "Runner", {1, 2, 3}, {}},
    {"System", 0x10094dc0, 0x10095490, "", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 32}, {33, 34}},
    {"Text", 0x10097680, 0x10097da0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30}, {}},
    {"Timer", 0x10099440, 0x10099b60, "Runner", {1, 2, 3, 4, 5, 6, 7, 8}, {}},
    {"Variable", 0x1009e290, 0x1009ea50, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 48}, {}},
    {"Vector", 0x100a0220, 0x100a09e0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14}, {}},
    {"VirtualGraphicsObject", 0x100a2930, 0x100a30f0, "Runner", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20}, {}},
};

const RunRow* runOf(const char* runner) {
    for (const RunRow& r : kRuns)
        if (std::strcmp(r.runner, runner) == 0) return &r;
    return nullptr;
}

bool takes(const RunRow& r, int id) {
    for (int c : r.cases)
        if (c == id) return true;
    if (platform::isGame(platform::GameId::rikwa))
        for (int c : r.w_cases)
            if (c == id) return true;
    return false;
}
const char* find(const char* runner, int id) {
    for (const Row& r : kRows)
        if (r.id == id && std::strcmp(r.runner, runner) == 0) return r.name;
#ifdef BLOOMOO_HAS_rikwa
    // methodids_rikwa.cpp is built only with rikwa; without it no game is rikwa
    if (platform::isGame(platform::GameId::rikwa))
        if (const char* n = methodByIdRikwa(runner, id)) return n;
#endif
    return nullptr;
}
}

// CMC_RunnerFactory::getRunner 0x10080720 (W 0x10080bb0) by type, the runner's table name; null
// for a type whose runner this port has no table of (the dummy runner, FILTER, STATICFILTER,
// and the types the factory has none for, whose own vtable 0x64 runner
// was not read)
static const char* runnerOf(int type) {
    switch (type) {
    case 1: case 2: case 3: case 4: case 0xc: return "Variable";
    case 10: case 0xb: return "BasicCondition";
    case 0xd: return "Behaviour";
    case 100: return "Mouse";
    case 0x65: return "Keyboard";
    case 0x66: return "Rand";
    case 0x67: return "CanvasObserver";
    case 1000: return "Application";
    case 0x3e9: return "Episode";
    case 0x3ea: return "Scene";
    case 2000: return "Animo";
    case 3000: return "Groupped";
    case 0x7d1: return "Button";
    case 0x7d2: return "Font";
    case 0x7d4: return "Sequence";
    case 0x7d5: return "Sound";
    case 0x7d6: return "Text";
    case 0x7d7: return "Timer";
    case 0x7d8: return "Image";
    case 0x7d9: return "EditBox";
    case 0x7db: return "NetServer";
    case 0x7dc: return "NetClient";
    case 0x7dd: return "Dialog";
    case 0x7e0: return "Vector";
    case 0x7e1: return "Path";
    case 0x7e2: case 0x7e3: return "Quene";
    case 0x7e4: return "Canvas";
    case 0x7e8: return "Movie";
    case 0x7e5: return "Pattern";
    case 0x7e6: return "Scroll";
    case 0x7e7: return "Joystick";
    case 0x7ea: return "GrBuffer";
    case 0x7eb: return "Internet";
    case 0xbb9: return "Array";
    case 0xbba: return "Structure";
    case 0xbbb: return "Database";
    case 0xbbc: return "Class";
    case 0xbbd: return "VirtualGraphicsObject";
    case 0xbbe: return "MultiArray";
    case 11000: return "System";
    case 12000: case 4000: return "CNVLoader";  // 4000 is this port's id for it
    default: return nullptr;
    }
}

const char* runnerName(int type) { return runnerOf(type); }

// W's names the N table lacks (methodids_rikwa.cpp), by name
static int rikwaIdOf(const char* runner, const char* name) {
#ifdef BLOOMOO_HAS_rikwa
    for (int id = 1; id < 0x200; id++)
        if (const char* n = methodByIdRikwa(runner, id); n && std::strcmp(n, name) == 0) return id;
#endif
    return -1;
}

static int idOf(const char* runner, const char* name) {
    for (const Row& r : kRows)
        if (std::strcmp(r.runner, runner) == 0 && std::strcmp(r.name, name) == 0) return r.id;
    if (platform::isGame(platform::GameId::rikwa)) return rikwaIdOf(runner, name);
    return -1;
}

int resolveMethod(int type, const char* name) {
    if (int id = idOf("Runner", name); id >= 0) return id;
    if (type == 0) return -1;
    const char* runner = runnerOf(type);
    return runner ? idOf(runner, name) : -1;
}

IdCall methodById(int type, int id) {
    IdCall c;
    const char* runner = runnerOf(type);
    const RunRow* r = runner ? runOf(runner) : nullptr;
    if (!r) return c;
    if (takes(*r, id)) {
        // the one case no prepareMthHashSet names (runcases.py over the 39 runners, both dlls):
        // CMC_Animo_Runner::isPaused N 0x10030e20 / W 0x10031170
        if (std::strcmp(runner, "Animo") == 0 && id == 14) {
            c.kind = IdCall::AnimoIsPaused;
            return c;
        }
        // every other case calls the method its name has (the callee of each case was read)
        if ((c.name = find(runner, id))) c.kind = IdCall::Call;
        return c;
    }
    // the run's fallback: CMC_NetPeer_Runner::run, then CMC_Runner::run, or nothing
    for (const char* fb = r->fallback; *fb;) {
        const RunRow* f = runOf(fb);
        if (!f) break;
        if (takes(*f, id)) {
            if ((c.name = find(fb, id))) c.kind = IdCall::Call;
            return c;
        }
        fb = f->fallback;
    }
    // an id no switch on the way takes: null
    c.kind = IdCall::Null;
    return c;
}

}
