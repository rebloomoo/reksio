#pragma once
// object definitions from .cnv/.def/.class files (CMElementsLoader / CMElement)
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::script {

struct CnvProperty {
    // CMProperty() N 0x100dbea0 / W 0x100dbf20: both strings ""
    std::string name, value;
    // CMProperty::setName N 0x100dbfd0 / W 0x100dc050: +0x10 = the name (unreachable in RiKN/RiKwA:
    // no reference but the export table)
    void setName(const std::string& n) { name = n; }
};

struct CnvElement {
    std::string name;
    std::vector<CnvProperty> props;  // in file order, duplicates kept
    std::vector<CnvElement*> children;

    bool has(const std::string& key) const;
    // first property with this exact name, "" when missing
    std::string get(const std::string& key) const;
    int getInt(const std::string& key) const;
    double getDouble(const std::string& key) const;
    bool getBool(const std::string& key) const;
    std::vector<std::string> getList(const std::string& key) const;
    // CMElement::getPropertyPointValue N 0x100da040 / W 0x100da0c0: (0, 0) without the property, else
    // CMProperty::getPointValue N 0x100dc0c0 / W 0x100dc140: toVector, x = toNumber([0]), y =
    // toNumber([1]) with no count test. unreachable in RiKN/RiKwA: the one caller is CMC_Movie
    // 0x1006eb00 (no MOVIE in either game)
    std::pair<int, int> getPoint(const std::string& key) const;
    std::string type() const { return get("TYPE"); }

    // the dead part of CMElement's export surface (no reference but the export table: unreachable
    // in RiKN/RiKwA)
    // CMElement::setName N 0x1001a7b0 / W 0x1001ab00: +0x10 = the name
    void setName(const std::string& n) { name = n; }
    // CMElement::isPropertyAvailable N 0x100d9890 / W 0x100d9910: CMProperties::get(name) != null
    bool isPropertyAvailable(const std::string& key) const { return has(key); }
    // CMElement::hasProperty N 0x100da2b0 / W 0x100da330: contains(Upper(name)), the stored names as
    // they were read
    bool hasProperty(const std::string& key) const;
    // CMElement::setProperty N 0x100d9b00 / W 0x100d9b80: the first property of the name gets the
    // value (CMProperty::setValue N 0x100dc310), none: nothing
    void setProperty(const std::string& key, const std::string& value);
    // CMElement::removeProperty N 0x100d9bc0 / W 0x100d9c40: CMProperties vt 0x40 (remove N
    // 0x100dbd80: CXVector::remove, then the delete) of get(name); a missing one removes nothing
    void removeProperty(const std::string& key);
    // CMElement::getPropertySizeValue N 0x100da100 / W 0x100da180: (0, 0) without the property, else
    // CMProperty::getSizeValue N 0x100dc150 / W 0x100dc1d0, getPointValue's body
    std::pair<int, int> getSize(const std::string& key) const;
};

struct CnvFile {
    std::vector<std::unique_ptr<CnvElement>> elements;
    std::map<std::string, CnvElement*> index;
    CnvElement* find(const std::string& name) const;
};

// parses decoded text lines
CnvFile parseCnvLines(const std::vector<std::string>& lines);
// parses raw file bytes (handles the cipher)
CnvFile parseCnv(const std::string& data);

}
