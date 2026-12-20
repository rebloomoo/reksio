#include "script/properties.h"

#include "script/xstring.h"

namespace bloomoo::script {

std::vector<CnvProperty> readProperties(formats::TextFileReader& reader) {
    std::vector<CnvProperty> props;
    while (!reader.eof()) {
        std::vector<std::string> t = tokenize(reader.getLine(), "=\n");
        CnvProperty p;
        p.name = t.size() > 0 ? t[0] : "";
        p.value = t.size() > 1 ? t[1] : "";
        props.push_back(p);
    }
    return props;
}

}
