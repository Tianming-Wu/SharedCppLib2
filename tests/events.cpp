#include "thread.hpp"
#include "timer.hpp"

#include <stdexcept>
#include <string>

using namespace scl2::event;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

struct source : object {
    signal<const std::string&> changed;
};

struct receiver : object {
    using object::object;
    void receive(const std::string& value) { result = value; }
    std::string result;
};

void lifetime()
{
    application app;
    source sender;
    receiver target;
    object::connect(&sender, &source::changed, &target, &receiver::receive);
    auto* parent = new object;
    for (int i = 0; i < 5; ++i) {
        auto* child = new receiver(parent);
        object::connect(&sender, &source::changed, child, &receiver::receive);
        child->destroyLater();
    }
    std::string value = "original";
    sender.changed.emit(value);
    value = "overwritten";
    delete parent;
    application::post([] { application::exit(); });
    app.run();
    CHECK(target.result == "original");
}

int main()
{
    lifetime();
}
