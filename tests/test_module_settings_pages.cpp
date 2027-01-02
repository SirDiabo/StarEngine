#include "TestHelper.h"
#include "Core/ModuleSettingsPages.h"

namespace {

ModuleSettingsPage Page(const char* module, const char* title) {
    ModuleSettingsPage page;
    page.moduleName = module;
    page.title = title;
    page.rows = []() { return std::vector<ModuleSettingRow>(1); };
    return page;
}

}

TEST(pages_register_in_order_and_can_be_listed) {
    ModuleSettingsPages pages;
    std::string error;
    REQUIRE(pages.Register(Page("Lobby", "Lobby"), error));
    REQUIRE(pages.Register(Page("Steam", "Steam"), error));
    const std::vector<ModuleSettingsPage> listed = pages.GetPages();
    REQUIRE(listed.size() == 2);
    CHECK(listed[0].title == "Lobby" && listed[1].title == "Steam");
    CHECK(listed[0].rows().size() == 1);
}

TEST(built_in_titles_duplicates_and_bad_pages_are_refused) {
    ModuleSettingsPages pages;
    std::string error;
    for (const char* reserved : { "General", "Maps", "Rendering", "Save Files", "Collision", "Audio", "Networking" }) {
        CHECK_MSG(!pages.Register(Page("M", reserved), error), reserved);
        CHECK(!error.empty());
    }
    REQUIRE(pages.Register(Page("A", "Shared"), error));
    CHECK(!pages.Register(Page("B", "Shared"), error));
    CHECK(!pages.Register(Page("", "NoModule"), error));
    CHECK(!pages.Register(Page("../x", "Escape"), error));
    CHECK(!pages.Register(Page("M", ""), error));
    CHECK(!pages.Register(Page("M", std::string(33, 'a').c_str()), error));
    CHECK(!pages.Register(Page("M", "two\nlines"), error));
    ModuleSettingsPage noRows = Page("M", "NoRows");
    noRows.rows = nullptr;
    CHECK(!pages.Register(noRows, error));
    CHECK(pages.GetPages().size() == 1);
}

TEST(the_page_count_is_capped) {
    ModuleSettingsPages pages;
    std::string error;
    for (size_t i = 0; i < ModuleSettingsPages::kMaxPages; i++) {
        const std::string title = "Page" + std::to_string(i);
        REQUIRE(pages.Register(Page("M", title.c_str()), error));
    }
    CHECK(!pages.Register(Page("M", "OneTooMany"), error));
}

TEST(unregistering_a_module_removes_all_of_its_pages) {
    ModuleSettingsPages pages;
    std::string error;
    REQUIRE(pages.Register(Page("A", "One"), error));
    REQUIRE(pages.Register(Page("B", "Two"), error));
    REQUIRE(pages.Register(Page("A", "Three"), error));
    pages.Unregister("A");
    const std::vector<ModuleSettingsPage> listed = pages.GetPages();
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].title == "Two");
    CHECK(pages.Register(Page("C", "One"), error));
}

TEST(a_page_can_sit_under_a_built_in_tab_only) {
    ModuleSettingsPages pages;
    std::string error;
    ModuleSettingsPage page = Page("Module", "Section");
    page.tab = "Networking";
    REQUIRE(pages.Register(page, error));
    CHECK(pages.GetPages()[0].tab == "Networking");
    ModuleSettingsPage unknown = Page("Module", "Other");
    unknown.tab = "Nowhere";
    CHECK(!pages.Register(unknown, error));
    CHECK(!error.empty());
}

TEST_MAIN()
