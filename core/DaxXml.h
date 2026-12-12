// Minimal read-only XML tree on top of expat (available to vendor modules and on the host).
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dax {

struct XmlNode {
    std::string name;
    std::map<std::string, std::string> attrs;
    std::vector<std::unique_ptr<XmlNode>> children;

    const std::string* attr(const std::string& key) const {
        auto it = attrs.find(key);
        return it == attrs.end() ? nullptr : &it->second;
    }
    const XmlNode* child(const std::string& n) const {
        for (auto& c : children)
            if (c->name == n) return c.get();
        return nullptr;
    }
};

// Parses a whole file; returns nullptr and fills *err on failure.
std::unique_ptr<XmlNode> parseXmlFile(const std::string& path, std::string* err);

}  // namespace dax
