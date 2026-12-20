#pragma once
// the scenes a scene can go to next, found in the game's own scripts ahead of time (assetpack writes
// them into the web manifest as "next" lines, the page fetches those scenes in the background).
// a scene change is <episode or application>^GOTO(arg); arg is a quoted name, or a variable whose
// values are followed through what the scripts set it to: quoted names, other variables,
// <store>^GET("KEY") of a store the scripts SET / GSET under that key, and a behaviour's $1 .. $n,
// what each RUN / RUNC of that behaviour passes. only the scripts of the scene
// (its cnv, classes and sequences, and the tables of its folder), its episode's and the application's
// count. what cannot be followed to a name (a value built at run time, one only a save holds, a name
// no scene or episode has) is given back as a line of its own, never guessed
#include <map>
#include <set>
#include <string>
#include <vector>

namespace bloomoo::formats {

struct ReachIndex {
    // upper case names: the scenes, and the episodes and the application (what GOTO is called on)
    std::set<std::string> scenes, runners;
    // the boards (upper case): cnvs no scene, episode or the application owns, loaded by name at run time. a goto
    // target that names one is the board's scene's way there (ric's arcade: GOTO(G_SARCADEOBJECTS) of a room name
    // the code sends to the arcade instead), fetched ahead as a board ("fnext"), not a scene
    std::set<std::string> boards;
    // every cell of the game's tables (upper case): what a database's row, a structure filled from it, can hold
    std::set<std::string> cells;
    // episode -> the scene it starts with (STARTWITH); a GOTO to an episode goes there
    std::map<std::string, std::string> startWith;

    struct Arg {
        enum Kind { Lit, Var, Store, Param, Expr } kind = Expr;
        // Lit: the name; Var: the variable; Store: the store and its key; Param: the behaviour whose code it is
        // in and the number of its argument ($1); Expr: the text
        std::string a, b;
    };
    struct Call {
        std::string file;
        Arg arg;
        std::string text;  // as written, for the log
        std::string owner;  // the object whose code it is in (NAME:CODE=...)
        // a goto of a variable set earlier on its line: that value
        bool hasLocal = false;
        Arg local;
    };
    std::vector<Call> gotos;
    // variable -> each SET of it (and its VALUE= default, as a Lit)
    std::map<std::string, std::vector<Call>> varSets;
    // store + '\t' + key -> each SET / GSET of it
    std::map<std::string, std::vector<Call>> storeSets;
    // array -> each ADD of it: the file and the arguments as written (ARR^GET(n) of a goto is item n:
    // the n-th argument of an ADD of several, any argument of an ADD of one)
    std::map<std::string, std::vector<std::pair<std::string, std::vector<std::string>>>> adds;
    // file -> what its __INIT__ names: the behaviours it runs right away (BFITMP0 of an @IF) and __INIT__ itself
    std::map<std::string, std::set<std::string>> inits;
    // behaviour -> each RUN / RUNC of it: the file and the arguments as written
    std::map<std::string, std::vector<std::pair<std::string, std::vector<std::string>>>> runs;

    // every script of the game, path -> its lines (decoded)
    void add(const std::string& path, const std::vector<std::string>& lines);
};

struct Reach {
    std::vector<std::string> next;        // scene names, in the order first found, the scene itself left out
    size_t near = 0;                      // how many of them a goto of the scene's own code leads to (they come first)
    // the ones a goto of its __INIT__ (or a behaviour its __INIT__ names) leads to by name: where it goes on by
    // itself as it starts (ric's START to INTRO_1)
    std::vector<std::string> sure;
    std::vector<std::string> unresolved;  // one line per goto target that leads to no name: built at run time
    std::vector<std::string> boards;      // the boards goto targets name (upper case)
    // one line per goto target that names nothing of the game (no scene, episode, board or file: "NULL", "0"),
    // never fetched; said, not counted as unresolved
    std::vector<std::string> nofile;
    // what of those the page can read at run time (vfs_ahead.cpp, engine/peek.h): "var NAME", "store OBJ KEY"
    // (a store's database rows under KEY), "array OBJ" (its items), "field OBJ FIELD" (a structure's field)
    std::vector<std::string> watch;
};

// `scripts`: the paths (as given to add) that count for this scene; `own`: those that are the scene's own.
// the scenes a goto of the scene's own code leads to (one in its own scripts, or in a behaviour they RUN)
// come first, those of gotos elsewhere (the episode's, fed through a variable or a store) after them
Reach sceneReach(const ReachIndex& idx, const std::string& scene, const std::set<std::string>& scripts,
                 const std::set<std::string>& own = {});

// names built at run time from a quoted start and end around a variable ("$COMMON\HELP\"+NAME+"_A.IMG"):
// each as written, start and end (either may be empty, not both)
struct NameTemplate {
    std::string pre, post;
    bool operator<(const NameTemplate& o) const { return pre != o.pre ? pre < o.pre : post < o.post; }
};
std::set<NameTemplate> nameTemplates(const std::vector<std::string>& lines);
// every quoted word of the lines (upper case), what a template's variable can be given
std::set<std::string> quotedWords(const std::vector<std::string>& lines);
// every cell of a table's rows (split at '|', upper case, at least two characters)
std::set<std::string> tableCells(const std::vector<std::string>& lines);

// a scene's cnv lines: the variables whose value a CNVLOADER^LOAD of __INIT__ (or of a behaviour it runs, in turn)
// takes with ".CNV" after it (ric's ARCADE: VARSTEMP0^SET([G_SARCADEOBJECTS+".CNV"]);CNVLOADER^LOAD(VARSTEMP0) in
// __LOAD_DB__): the board it loads as it starts is the one that variable names then (upper case, in the order found).
// a variable that code sets from a store comes back as "store STORE KEY" (rikn's ARCADE: @STRING("SSCENE",
// GSAVE^GET("ARCADE_SCENE_NAME"))), what engine/peek.h reads; a plain name is "var NAME"'s
std::vector<std::string> initBoardVars(const std::vector<std::string>& lines);
// the files __INIT__ (or a behaviour it runs, in turn) loads by a variable's value and a quoted end, [NAME+"END"] on a
// line with a ^LOAD( (ric's DIALOGS: [G_SDIALOGCHARACTER+".ANN"], [G_SDIALOGCHARACTER+"_TLO.IMG"], the character the
// room going there set): upper case, in the order found, no ".CNV" (those are initBoardVars')
struct InitLoad {
    std::string var, post;
    bool operator==(const InitLoad& o) const { return var == o.var && post == o.post; }
};
std::vector<InitLoad> initLoads(const std::vector<std::string>& lines);

// the argument text of a call, split at its top level commas (quotes and brackets kept whole)
std::vector<std::string> splitArgs(const std::string& inside);

}
