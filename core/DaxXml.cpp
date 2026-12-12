#include "DaxXml.h"

#include <expat.h>

#include <cstdio>

namespace dax {

namespace {
struct Ctx {
    std::unique_ptr<XmlNode> root;
    std::vector<XmlNode*> stack;
};

void onStart(void* ud, const XML_Char* name, const XML_Char** atts) {
    auto* c = static_cast<Ctx*>(ud);
    auto n = std::make_unique<XmlNode>();
    n->name = name;
    for (int i = 0; atts[i]; i += 2) n->attrs[atts[i]] = atts[i + 1];
    XmlNode* raw = n.get();
    if (c->stack.empty())
        c->root = std::move(n);
    else
        c->stack.back()->children.push_back(std::move(n));
    c->stack.push_back(raw);
}

void onEnd(void* ud, const XML_Char*) { static_cast<Ctx*>(ud)->stack.pop_back(); }
}  // namespace

std::unique_ptr<XmlNode> parseXmlFile(const std::string& path, std::string* err) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        if (err) *err = "cannot open " + path;
        return nullptr;
    }
    Ctx ctx;
    XML_Parser p = XML_ParserCreate(nullptr);
    XML_SetUserData(p, &ctx);
    XML_SetElementHandler(p, onStart, onEnd);
    char buf[16384];
    bool ok = true;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        bool last = n < sizeof(buf);
        if (XML_Parse(p, buf, static_cast<int>(n), last) == XML_STATUS_ERROR) {
            if (err)
                *err = path + ":" + std::to_string(XML_GetCurrentLineNumber(p)) + ": " +
                       XML_ErrorString(XML_GetErrorCode(p));
            ok = false;
            break;
        }
        if (last) break;
    }
    XML_ParserFree(p);
    fclose(f);
    if (ok && !ctx.root && err) *err = path + ": empty document";
    return ok ? std::move(ctx.root) : nullptr;
}

}  // namespace dax
