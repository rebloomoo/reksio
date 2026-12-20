#pragma once
// the board (plansza) the current scene shows, for the debug texts only (web/index.html's memory line, the
// stalls log, the overlay's top line): the last board file the scene read. a board is a cnv a script loads
// at run time (CNVLOADER^LOAD, risp's dynamic cnv) or, on the web, a file the manifest calls one (an "fnext"
// key or a file such a line names, a "boardfirst" key: rikn's cutscene tables, rikwa's cutscene texts).
// nothing here reaches the game: no trace line, no file, no script value. empty when the scene has none; a
// scene's unload clears it (Engine::forgetScene)
#include <string>

namespace bloomoo::platform {

// the label of a board file: its name without folder and extension, lower case; a "__" file (rikn's
// cutscenki/00a_intro/__scena.txt) is named by its folder
std::string boardLabel(const std::string& path);
void noteBoard(const std::string& path);
// a CNVLOADER^RELEASE: that board goes, the one before it is the current one again
void releaseBoard(const std::string& path);
void clearBoard();
// "" when there is none
std::string currentBoard();

}  // namespace bloomoo::platform
