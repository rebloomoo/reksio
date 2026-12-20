#include "script/cnv.h"

#include "engine/game.h"
#include "formats/textcoder.h"
#include "objects/behaviour.h"
#include "script/xstring.h"

namespace bloomoo::script {

// CMProperties::contains 0x1000267b / get 0x10001898: first property of that exact name
bool CnvElement::has(const std::string& key) const {
    for (auto& p : props)
        if (p.name == key) return true;
    return false;
}

std::string CnvElement::get(const std::string& key) const {
    for (auto& p : props)
        if (p.name == key) return p.value;
    return "";
}

// CMProperty getIntValue 0x100069b0 (atoi), getDoubleValue 0x1000670d (atof), getBoolValue
// 0x1000519b (upper case equals "TRUE"), getListValue 0x100018bb (toVector on ", \n\r")
int CnvElement::getInt(const std::string& key) const { return toNumber(get(key)); }
double CnvElement::getDouble(const std::string& key) const {
    // risp: getPropertyDoubleValue 0x10041ad0 is 0.0 without the property, else getDoubleValue 0x10043570's 0.0
    if (auto d = engine::game().cnvDouble) return d(get(key));
    return toDouble(get(key));
}
bool CnvElement::getBool(const std::string& key) const { return upper(get(key)) == "TRUE"; }
std::vector<std::string> CnvElement::getList(const std::string& key) const { return tokenize(get(key), ", \n\r"); }

std::pair<int, int> CnvElement::getPoint(const std::string& key) const {
    if (!has(key)) return {0, 0};
    std::vector<std::string> v = getList(key);
    // fewer than two items: the list's zeroed slot, a null CXString, is read through
    if (v.size() < 2 && objects::strictMode()) objects::strictCrash("CMProperty::getPointValue 0x100dc0c0 (fewer than two items)");
    int x = v.size() > 0 ? toNumber(v[0]) : 0;
    int y = v.size() > 1 ? toNumber(v[1]) : 0;
    return {x, y};
}

bool CnvElement::hasProperty(const std::string& key) const { return has(upper(key)); }

void CnvElement::setProperty(const std::string& key, const std::string& value) {
    for (auto& p : props)
        if (p.name == key) {
            p.value = value;
            return;
        }
}

void CnvElement::removeProperty(const std::string& key) {
    for (auto it = props.begin(); it != props.end(); ++it)
        if (it->name == key) {
            props.erase(it);
            return;
        }
}

std::pair<int, int> CnvElement::getSize(const std::string& key) const {
    if (!has(key)) return {0, 0};
    std::vector<std::string> v = getList(key);
    // fewer than two items: the list's zeroed slot, a null CXString, is read through
    if (v.size() < 2 && objects::strictMode()) objects::strictCrash("CMProperty::getSizeValue 0x100dc150 (fewer than two items)");
    int x = v.size() > 0 ? toNumber(v[0]) : 0;
    int y = v.size() > 1 ? toNumber(v[1]) : 0;
    return {x, y};
}

CnvElement* CnvFile::find(const std::string& name) const {
    auto it = index.find(name);
    return it == index.end() ? nullptr : it->second;
}

// CMElements add (vt+0x2c) appends; get 0x1000597a / contains 0x10003b2f return the first match
static CnvElement* addElement(CnvFile& f, const std::string& name) {
    auto e = std::make_unique<CnvElement>();
    e->name = name;
    CnvElement* p = e.get();
    f.elements.push_back(std::move(e));
    f.index.emplace(name, p);
    return p;
}

// CMElementsLoader::getLine 0x1000554c (body 0x100dab60) over CTextCoder::getLine, which hands
// out each line with a '\n' appended: tabs removed, the last char cut when the line is longer
// than two (so the '\n' goes unless the text is at most one char), appended and the whole
// trimmed of spaces; a '/' anywhere joins the next line on, and every '/' is removed at the end
static std::string loaderLine(const std::vector<std::string>& lines, size_t& i) {
    std::string out;
    for (;;) {
        std::string l = lines[i++] + "\n";
        std::string t;
        for (char c : l)
            if (c != '\t') t += c;
        bool more = t.find('/') != std::string::npos;
        out += t.size() > 2 ? leftN(t, (int)t.size() - 1) : t;
        out = allTrim(out);
        if (i >= lines.size() || !more) break;
    }
    std::string r;
    for (char c : out)
        if (c != '/') r += c;
    return r;
}

// CMElementsLoader::load 0x100062ad (body 0x100dada0): per line, tokens split on ":=\n" by
// CStringTokenizer 0x10003521; a line starting with '!' ends the file, '#' is skipped. the
// tokens are consumed in a loop: DEF/OBJECT/IMPORT/ADD/APPLY leave the rest to be read as a
// new statement, a property takes every remaining token joined with spaces
CnvFile parseCnvLines(const std::vector<std::string>& lines) {
    CnvFile f;
    bool stopped = false;
    for (size_t i = 0; i < lines.size();) {
        std::string line = loaderLine(lines, i);
        if (!line.empty() && line[0] == '!') stopped = true;
        if (stopped || (!line.empty() && line[0] == '#')) continue;
        // riu's CMElementsLoader::load 0x1007ec30 splits on " :=\n" (0x100f38c0): a space ends a token too, so a
        // property's value is its words joined with one space each and a ':' or '=' in it becomes a space
        auto tok = tokenize(line, engine::game().cnvSpaceDelimits ? " :=\n" : ":=\n");
        // risp's CMElementsLoader::load 0x100426b0 runs CXString::Upper on each token it takes (the first, OBJECT's
        // and IMPORT's names, the key, ADD's and APPLY's targets and every value word): the same as upper-casing
        // them all here, the delimiters being no letters. it has no DEF branch: a "DEF..." token is an element name
        const bool upperTokens = engine::game().cnvUpperTokens;
        if (upperTokens)
            for (auto& t : tok) t = upper(t);
        size_t k = 0;
        while (k < tok.size()) {
            std::string t0 = tok[k++];
            if (t0 == "DEF" && !upperTokens) {
                // "DEF?NAME(K=V|K=V)": the name from index 4 to '(', properties inside the parens
                int lp = (int)line.find('(');
                int rp = (int)line.rfind(')');
                if (lp < 4 || rp < lp) break;  // a negative Mid length in the dll
                CnvElement* e = addElement(f, midRange(line, 4, lp));
                for (auto& part : tokenize(midRange(line, lp + 1, rp), "|")) {
                    int eq = (int)part.find('=');
                    if (eq < 0) continue;  // Left(-1) in the dll
                    e->props.push_back({allTrim(leftN(part, eq)), allTrim(fromIndex(part, eq + 1))});
                }
                break;
            }
            if (t0 == "OBJECT") {
                if (k >= tok.size()) break;
                const std::string& name = tok[k++];
                if (f.find(name)) break;
                addElement(f, name);
                continue;
            }
            if (t0 == "IMPORT") {
                if (k < tok.size()) {
                    const std::string& name = tok[k++];
                    if (!f.find(name)) addElement(f, name)->props.push_back({"TYPE", "SEQUENCE"});
                }
                continue;
            }
            CnvElement* e = f.find(t0);
            if (!e) break;
            if (k >= tok.size()) continue;
            std::string key = tok[k++];
            if (key == "ADD") {
                if (k < tok.size()) {
                    CnvElement* parent = f.find(tok[k++]);
                    if (!parent) break;
                    parent->children.push_back(e);
                }
                continue;
            }
            if (key == "APPLY") {
                if (k < tok.size()) {
                    CnvElement* child = f.find(tok[k++]);
                    if (!child) break;
                    e->children.push_back(child);
                }
                continue;
            }
            if (k < tok.size()) {
                // addProperty(name, value) 0x100074f0 appends
                std::string v;
                while (k < tok.size()) {
                    v += tok[k++];
                    if (k < tok.size()) v += " ";
                }
                e->props.push_back({key, v});
            } else if (!e->has(key)) {
                // addProperty(name) 0x10004467 only when missing
                e->props.push_back({key, ""});
            }
        }
    }
    return f;
}

CnvFile parseCnv(const std::string& data) {
    // risp's CTextCoder reads through a CFile (formats/textcoder_risp.cpp)
    if (auto risp = engine::game().textLinesRisp) return parseCnvLines(risp(data));
    return parseCnvLines(formats::readTextLines(data));
}

}
