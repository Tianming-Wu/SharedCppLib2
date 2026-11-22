#include <arguments.hpp>

#include <cassert>
#include <map>

int main(int argc, char** argv)
{
    scl2::arguments args(argc, argv);
    scl2::string name;
    int count = 0;
    bool verbose = false;
    int level = 0;
    const std::map<scl2::string, int> levels{{"low", 1}, {"high", 3}};

    assert(!args.addParameter("missing", name, "default_name"));
    assert(name == "default_name");
    assert(args.addParameter("name", name));
    assert(name == "Alice");
    assert(args.addParameter("count", count, 10));
    assert(count == 42);
    assert(args.addFlag("verbose", verbose));
    assert(verbose);
    assert(args.addEnum("level", level, levels, 1));
    assert(level == 3);
}
