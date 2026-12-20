#pragma once
// resources of a PE image (nemo.exe), as FindResource / LoadResource see them by type and id:
// RT_CURSOR 1, RT_ICON 3, RT_GROUP_CURSOR 12, RT_GROUP_ICON 14 ...
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace bloomoo::formats {

// every resource of a type with a numeric id, first language, viewing into `image`
std::map<uint32_t, std::string_view> peResources(const std::string& image, uint32_t type);
// one of them
std::optional<std::string_view> peResource(const std::string& image, uint32_t type, uint32_t id);

}
