#include <libcroc.h>
#include "catch.hpp"

TEST_CASE("safe filename", "[util]")
{
    const char *good[] = {
        "A.BIN",
        "ABC",
        "file name",
        ".hidden",
        "A_B-1.2",
    };

    const char *bad[] = {
        "",
        ".",
        "..",
        "../A.BIN",
        "..\\A.BIN",
        "a/b",
        "a\\b",
        "C:A.BIN",
        "a\nb",
        "a\rb",
        "a\tb",
        "a\x7f" "b",
    };

    for(const char *s : good) {
        INFO(s);
        CHECK(croc_util_is_safe_filename(s) == 1);
    }

    for(const char *s : bad) {
        INFO(s);
        CHECK(croc_util_is_safe_filename(s) == 0);
    }

    CHECK(croc_util_is_safe_filename(nullptr) == 0);
}
