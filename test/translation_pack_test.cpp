#include "translation_resources.hpp"
#include "languages.hpp"
#include "i18n.hpp"
#include <cassert>
#include <fstream>

int main(int argc, char** argv)
{
    using namespace scl2::i18n;
    using namespace scl2::i18n::literals;
    Translator t;
    {
        const auto embedded = scl2::ResourceView::parse(languages::resources());
        assert(embedded && load_resource(t, *embedded, "en-US"));
        assert(!load_resource(t, *embedded, "unknown"));
        assert(t.tr("demo.days"_tr[1]) == L"Tomorrow");
        assert(argc == 2);
        std::ifstream file(argv[1], std::ios::binary);
        assert(file);
        scl2::ResourcePack disk;
        disk.load(file);
        assert(load_resource(t, disk, "zh-CN"));
    }
    t.set_language("zh-CN");
    assert(t.tr("demo.days"_tr[1]) == L"明天");
    assert(t.tr("demo.event"_tr(scl2::xstring("Alice"), 42)) == L"42的Alice");
}
