// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "build.h"
#include "test.h"

namespace {

// The conditions around the first line with "x.c", as "1:if(A) 3:else()", or "?" when the file cannot be read.
std::string around(const std::string& path, const std::string& text) {
    const rsmo::BuildConditions conditions(path, text);
    if (!conditions.known()) return "?";
    std::string all;
    const auto lines = rsmo::linesWith(text, "x.c");
    if (lines.empty()) return "no x.c";
    for (const rsmo::Line& line : conditions.around(lines[0].number)) all += (all.empty() ? "" : " | ") + std::to_string(line.number) + ":" + line.text;
    return all;
}

}  // namespace

TEST(conditions_in_cmake) {
    const std::string name = "src/CMakeLists.txt";
    EXPECT(around(name, "if(ARCH MATCHES arm)\n  list(APPEND S x.c)\nendif()\n") == "1:if(ARCH MATCHES arm)");
    EXPECT(around(name, "if(A)\nendif()\nset(S x.c)\n") == "");
    EXPECT(around(name, "IF (A)\n  if(B)\n    set(S y.c)\n  elseif( C )\n    set(S\n      x.c)\n  endif(B)\nELSE()\nENDIF()\n") == "1:IF (A) | 2:if(B) | 4:elseif( C )");
    EXPECT(around(name, "if(A)\nelse()\n\tset(S x.c)\nendif()\n") == "1:if(A) | 2:else()");
    EXPECT(around(name, "if(A AND  # why\n   (B OR C))\n  set(S x.c)\nendif()\n") == "1:if(A AND (B OR C))");
    EXPECT(around(name, "# if(A)\nset(S x.c)\niffy(B)\n") == "");
    EXPECT(around(name, "if(A)\nset(S x.c)\n") == "?");
    EXPECT(around(name, "set(S x.c)\nendif()\n") == "?");
    EXPECT(around(name, "if(A\nset(S x.c)\n") == "?");
    EXPECT(around("cmake/a.cmake", "if(A)\r\nset(S x.c)\r\nendif()\r\n") == "1:if(A)");
}

TEST(conditions_in_makefiles) {
    EXPECT(around("Makefile", "ifeq ($(ARCH),arm)\nobj-y += x.c\nendif\n") == "1:ifeq ($(ARCH),arm)");
    EXPECT(around("a/Kbuild", "ifdef A\nelse ifneq ($(B),)\n  ifndef C  # why\nS = \\\n  y.c \\\n  x.c\n  endif\nendif\n") == "1:ifdef A | 2:else ifneq ($(B),) | 3:ifndef C");
    // the lines of a recipe are shell code
    EXPECT(around("Makefile", "all:\n\tif test a; then \\\n\techo; \\\n\telse b; \\\n\tfi\nS = x.c\n") == "");
    EXPECT(around("src/Makefile.am", "if BUILD_X\nS += x.c\nelse !BUILD_X\nS += z.c\nendif BUILD_X\n") == "1:if BUILD_X");
    EXPECT(around("Makefile", ".if ${ARCH} == arm\n. ifdef B\nSRCS+= x.c\n. endif\n.elif C\n.endif\n") == "1:.if ${ARCH} == arm | 2:. ifdef B");
    EXPECT(around("Makefile", "S = a.c \\\n  else \\\n  x.c\n") == "");
}

TEST(conditions_in_other_build_files) {
    EXPECT(around("meson.build", "if host == 'arm'\n  s += 'x.c'\nelif b\nelse\nendif\n") == "1:if host == 'arm'");
    EXPECT(around("BUILD.gn", "if (is_arm) {\n  sources += [ \"x.c\" ]\n}\n") == "?");
    EXPECT(rsmo::isBuildFile("a/CMakeLists.txt") && rsmo::isBuildFile("Makefile.am") && !rsmo::isBuildFile("a/notes.txt"));
}
