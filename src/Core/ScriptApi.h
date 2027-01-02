#pragma once
#include "Core/ClassSignature.h"
#include <deque>
#include <functional>
#include <set>
#include <string>
#include <vector>

class Actor;
class Widget;

namespace ScriptApi {

struct Value {
    SigKind kind = SigKind::Void;
    bool isArray = false;
    bool b = false;
    long long i = 0;
    double f = 0.0;
    float v[3] = {};
    std::string s;
    unsigned object = 0;
    std::string objectKind;
    std::vector<Value> items;

    static Value Bool(bool value);
    static Value Int(long long value);
    static Value Float(double value);
    static Value String(std::string value);
    static Value Object(unsigned id, std::string objectKind);
    static Value Array(SigKind element, std::vector<Value> items);
    static Value FromText(SigKind kind, const std::string& text);
    std::string Text() const;
};

struct Field {
    std::string pin;
    SigType type;
    std::string def;
    bool required = false;
    std::string key;
    std::string description;
};

struct Names {
    std::string node;
    std::string script;
};

enum class Flow { Pure, Exec, Latent };
enum class Take { Hide, Replace };

struct Surface {
    std::string interfaceName;
    Take take;
    std::string reason;
};

struct Call {
    Actor* self = nullptr;
    Widget* widget = nullptr;
    std::vector<Value> args;

    bool Bool(size_t index) const { return index < args.size() && args[index].b; }
    long long Int(size_t index) const { return index < args.size() ? args[index].i : 0; }
    std::string String(size_t index) const { return index < args.size() ? args[index].s : std::string(); }
    unsigned Object(size_t index) const { return index < args.size() ? args[index].object : 0u; }
};

struct Result {
    std::vector<Value> values;
    std::string error;
};

struct Function {
    Names names;
    std::string description;
    Flow flow = Flow::Exec;
    std::vector<Field> params;
    std::vector<Field> returns;
    std::vector<Field> completion;
    std::string channel;
    std::function<Result(const Call&)> call;
    std::vector<Surface> surfaces;
};

struct Event {
    Names names;
    std::string description;
    std::vector<Field> params;
    std::vector<Surface> surfaces;
};

struct DataType {
    std::string name;
    std::string classPath;
    std::string description;
    std::vector<Field> fields;
};

struct Library {
    std::string moduleName;
    std::string category;
    std::vector<DataType> types;
    std::vector<Function> functions;
    std::vector<Event> events;
};

struct Listener {
    std::function<void(const Library&)> added;
    std::function<void(const Library&)> removed;
    std::function<void(const std::string& channel, const std::string& error, const std::vector<Value>& values)> completed;
    std::function<void(Actor*, Widget*, const Event&, const std::vector<Value>&)> event;
};

class Registry {
public:
    static Registry& Get();

    bool Register(const Library& library, std::string& outError);
    void Unregister(const std::string& moduleName);
    void Listen(const std::string& interfaceName, const Listener& listener);

    const Function* FindByScript(const std::string& name) const;
    const Function* FindByNode(const std::string& name) const;
    const Event* FindEventByScript(const std::string& name) const;
    std::vector<const Library*> Libraries() const;

    void MarkBound(const std::string& interfaceName, const std::string& scriptName);
    std::vector<std::string> Missing(const std::string& interfaceName) const;

    void Complete(const std::string& channel, const std::string& error, const std::vector<Value>& values = {});
    void Emit(Actor* actor, Widget* widget, const std::string& scriptName, const std::vector<Value>& values);

private:
    struct Stored {
        Library library;
        bool active = true;
    };
    std::deque<Stored> libraries;
    std::vector<std::pair<std::string, Listener>> listeners;
    std::set<std::pair<std::string, std::string>> bound;
};

bool IsTaken(const std::vector<Surface>& surfaces, const std::string& interfaceName, Take take);
bool IsSkipped(const std::vector<Surface>& surfaces, const std::string& interfaceName);

}
