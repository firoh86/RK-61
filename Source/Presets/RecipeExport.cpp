#include "RecipeExport.h"
#include "RecipeTable.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

namespace rk61::recipe
{
namespace
{
// ---- Árbol JSON con el orden de inserción (como los dict de Python) ----
struct Node
{
    enum class Type { Object, Array, Leaf, Null } type = Type::Object;
    std::vector<std::pair<std::string, Node>> members;   // Object
    std::vector<Node> items;                             // Array
    std::string text;                                    // Leaf (ya en JSON)

    static Node object() { return {}; }
    static Node array()  { Node n; n.type = Type::Array; return n; }
    static Node leaf (std::string t) { Node n; n.type = Type::Leaf; n.text = std::move (t); return n; }
    static Node null()   { Node n; n.type = Type::Null; return n; }

    Node* find (const std::string& key)
    {
        for (auto& m : members)
            if (m.first == key)
                return &m.second;
        return nullptr;
    }
    Node& member (const std::string& key, Node init)
    {
        if (auto* n = find (key))
            return *n;
        members.emplace_back (key, std::move (init));
        return members.back().second;
    }
    bool empty() const { return members.empty() && items.empty() && type != Type::Leaf; }
};

struct Seg
{
    bool isIndex = false;
    int index = 0;
    std::string key;
};

std::vector<Seg> split (const char* path)
{
    std::vector<Seg> out;
    std::string cur;
    auto push = [&out, &cur]
    {
        Seg s;
        if (! cur.empty() && cur.find_first_not_of ("0123456789") == std::string::npos)
        {
            s.isIndex = true;
            s.index = std::atoi (cur.c_str());
        }
        else
            s.key = cur;
        out.push_back (s);
        cur.clear();
    };
    for (const char* c = path; *c != 0; ++c)
    {
        if (*c == '/')
            push();
        else
            cur += *c;
    }
    push();
    return out;
}

// Como set_path() de rk61_preset.py: crea objetos y listas por el camino; los huecos de una lista
// se rellenan con {} (o null en el último nivel).
void setPath (Node& root, const std::vector<Seg>& path, size_t from, Node value)
{
    Node* cur = &root;
    for (size_t i = from; i + 1 < path.size(); ++i)
    {
        const bool nextIsIndex = path[i + 1].isIndex;
        if (path[i].isIndex)
        {
            while ((int) cur->items.size() <= path[i].index)
                cur->items.push_back (nextIsIndex ? Node::array() : Node::object());
            cur = &cur->items[(size_t) path[i].index];
            if (nextIsIndex && cur->type != Node::Type::Array)
                *cur = Node::array();
        }
        else
            cur = &cur->member (path[i].key, nextIsIndex ? Node::array() : Node::object());
    }
    const auto& last = path.back();
    if (last.isIndex)
    {
        while ((int) cur->items.size() <= last.index)
            cur->items.push_back (Node::null());
        cur->items[(size_t) last.index] = std::move (value);
    }
    else
    {
        if (auto* n = cur->find (last.key))
            *n = std::move (value);
        else
            cur->members.emplace_back (last.key, std::move (value));
    }
}

// ---- Números: float32 como el plugin, con el texto más corto que vuelve al mismo valor ----
std::string number (float v)
{
    if (v == 0.0f)
        return "0";
    if (std::floor (v) == v && std::fabs (v) < 1.0e15f)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%lld", (long long) v);
        return buf;
    }
    char buf[48];
    for (int p = 1; p <= 17; ++p)
    {
        std::snprintf (buf, sizeof (buf), "%.*g", p, (double) v);
        if (std::strtof (buf, nullptr) == v)
            break;
    }
    // Como Python: "1e-05" se queda igual; un número sin punto ni exponente tendría que ser entero (ya tratado arriba).
    return buf;
}

std::string quote (const std::string& s)
{
    std::string out = "\"";
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20)
                {
                    char buf[8];
                    std::snprintf (buf, sizeof (buf), "\\u%04x", c);
                    out += buf;
                }
                else
                    out += (char) c;   // UTF-8 tal cual (ensure_ascii=False)
        }
    }
    return out + "\"";
}

std::string valueText (const ParamInfo& p, float v)
{
    switch (p.kind)
    {
        case Kind::Bool:   return v >= 0.5f ? "true" : "false";
        case Kind::Int:    return std::to_string ((long long) std::lround (v));
        case Kind::Choice:
        {
            const long idx = std::lround (v);
            return (idx >= 0 && idx < p.numChoices) ? quote (p.choices[idx]) : std::to_string (idx);
        }
        case Kind::Float:  break;
    }
    return number (v);
}

// ---- Escritura con sangría de 2 espacios, como json.dump(indent=2) ----
void write (const Node& n, std::string& out, int indent)
{
    const std::string pad ((size_t) indent + 2, ' '), padEnd ((size_t) indent, ' ');
    switch (n.type)
    {
        case Node::Type::Leaf: out += n.text; return;
        case Node::Type::Null: out += "null"; return;
        case Node::Type::Object:
            if (n.members.empty()) { out += "{}"; return; }
            out += "{\n";
            for (size_t i = 0; i < n.members.size(); ++i)
            {
                out += pad + quote (n.members[i].first) + ": ";
                write (n.members[i].second, out, indent + 2);
                out += i + 1 < n.members.size() ? ",\n" : "\n";
            }
            out += padEnd + "}";
            return;
        case Node::Type::Array:
            if (n.items.empty()) { out += "[]"; return; }
            out += "[\n";
            for (size_t i = 0; i < n.items.size(); ++i)
            {
                out += pad;
                write (n.items[i], out, indent + 2);
                out += i + 1 < n.items.size() ? ",\n" : "\n";
            }
            out += padEnd + "]";
            return;
    }
}

bool isDefault (const ParamInfo& p, float v) { return v == p.defaultValue; }
}

std::string toJson (const std::string& name, const std::string& category,
                    const std::function<float (const char*)>& valueOf)
{
    Node root;
    root.members.emplace_back ("name", Node::leaf (quote (name)));
    root.members.emplace_back ("category", Node::leaf (quote (category)));

    const ParamInfo* engineParam = nullptr;   // p1_mode: los nombres de los motores
    for (const auto& p : params)
        if (std::strcmp (p.id, "p1_mode") == 0)
            engineParam = &p;

    Node global, modulation, fx;
    std::map<int, std::vector<std::pair<std::vector<Seg>, Node>>> partials;   // por capa: (ruta dentro de la capa, valor)
    std::map<int, Node> slots;                                                // ranuras de la matriz
    std::map<std::string, float> stored;

    for (const auto& p : params)
    {
        const float v = valueOf (p.id);
        stored[p.id] = v;
        const bool keep = ! isDefault (p, v);
        const auto path = split (p.path);

        if (path[0].key == "partials")
        {
            auto& list = partials[path[1].index];   // la capa existe aunque no tenga cambios
            if (keep)
                list.emplace_back (std::vector<Seg> (path.begin() + 2, path.end()), Node::leaf (valueText (p, v)));
            continue;
        }
        if (path[0].key == "modulation" && path.size() > 2 && path[1].key == "matrix")
        {
            auto& slot = slots[path[2].index];
            if (keep)
                slot.members.emplace_back (path[3].key, Node::leaf (valueText (p, v)));
            continue;
        }
        if (! keep)
            continue;
        auto& section = path[0].key == "global" ? global : (path[0].key == "modulation" ? modulation : fx);
        setPath (section, path, 1, Node::leaf (valueText (p, v)));
    }

    // Capas: hasta la última con contenido; "active" y "engine" siempre explícitos.
    Node plist = Node::array();
    for (int i = 0; i < 4; ++i)
    {
        const auto n = std::to_string (i + 1);
        const bool active = stored["p" + n + "_active"] >= 0.5f;
        auto& changes = partials[i];
        if (! active && changes.empty())   // apagada y sin cambios: no se escribe
            continue;
        while ((int) plist.items.size() < i)
        {
            Node gap;
            gap.members.emplace_back ("active", Node::leaf ("false"));
            plist.items.push_back (gap);
        }
        Node entry;
        entry.members.emplace_back ("active", Node::leaf (active ? "true" : "false"));
        entry.members.emplace_back ("engine", Node::leaf (valueText (*engineParam, stored["p" + n + "_mode"])));
        for (auto& c : changes)
        {
            if (c.first.size() == 1 && (c.first[0].key == "active" || c.first[0].key == "engine"))
                continue;
            setPath (entry, c.first, 0, c.second);
        }
        // Drawbars: si aparece alguno, van los 9.
        if (auto* organ = entry.find ("organ"))
            if (auto* db = organ->find ("drawbars"))
            {
                db->items.clear();
                for (int d = 1; d <= 9; ++d)
                    db->items.push_back (Node::leaf (std::to_string (std::lround (stored["p" + n + "_og_db" + std::to_string (d)]))));
            }
        plist.items.push_back (std::move (entry));
    }

    Node matrix = Node::array();
    for (int s = 0; s < 4; ++s)
        matrix.items.push_back (slots[s]);
    while (! matrix.items.empty() && matrix.items.back().members.empty())
        matrix.items.pop_back();
    if (! matrix.items.empty())
        modulation.members.emplace_back ("matrix", std::move (matrix));

    if (! global.empty())          root.members.emplace_back ("global", std::move (global));
    if (! plist.items.empty())     root.members.emplace_back ("partials", std::move (plist));
    if (! modulation.empty())      root.members.emplace_back ("modulation", std::move (modulation));
    if (! fx.empty())              root.members.emplace_back ("fx", std::move (fx));

    std::string out;
    write (root, out, 0);
    return out + "\n";
}
}
