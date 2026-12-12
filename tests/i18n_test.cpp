#include "../src/shell/i18n.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string_view>
int main() {
    using namespace i18n;
    configure(0, "de_DE.UTF-8"); assert(std::string_view(tr("Brett")) == "Brett");
    configure(0, "de-AT"); assert(!english);
    configure(0, "en_US"); assert(std::string_view(tr("Brett")) == "Board");
    configure(0, "fr_FR"); assert(english);
    configure(0, ""); assert(english);
    configure(1, "en_US"); assert(!english);
    configure(2, "de_DE"); assert(english);
    assert(std::string_view(tr("unknown")) == "unknown");
}
