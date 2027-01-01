# rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
# Copyright (C) 2026 Revengesuzuki
# SPDX-License-Identifier: GPL-3.0-or-later
#
# rsmovedonly objects on what the compiler of this build makes. The code includes nothing, so the compiler needs no settings.
file(REMOVE_RECURSE "${WORK}")

function(build folder name code)
  file(WRITE "${WORK}/code/${name}.cpp" "${code}")
  file(MAKE_DIRECTORY "${WORK}/${folder}/sub dir")
  if(MSVC)
    set(command "${COMPILER}" /nologo /c /Od ${ARGN} "${name}.cpp" "/Fo${WORK}/${folder}/sub dir/${name}.obj")
  else()
    set(command "${COMPILER}" -c -O0 ${ARGN} "${name}.cpp" -o "${WORK}/${folder}/sub dir/${name}.o")
  endif()
  execute_process(COMMAND ${command} WORKING_DIRECTORY "${WORK}/code" RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "the compiler does not take ${name}.cpp\n${out}${err}")
  endif()
endfunction()

function(state result)
  file(GLOB_RECURSE files LIST_DIRECTORIES true "${WORK}/*")
  set(all "")
  foreach(file IN LISTS files)
    string(APPEND all "${file}")
    if(NOT IS_DIRECTORY "${file}")
      file(SHA256 "${file}" hash)
      file(TIMESTAMP "${file}" time)
      string(APPEND all " ${hash} ${time}")
    endif()
    string(APPEND all "\n")
  endforeach()
  set(${result} "${all}" PARENT_SCOPE)
endfunction()

function(ask code pattern)
  state(before)
  execute_process(COMMAND "${TOOL}" objects ${ARGN} WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
  state(after)
  if(NOT status EQUAL ${code} OR NOT "${out}${err}" MATCHES "${pattern}")
    message(FATAL_ERROR "objects ${ARGN}: exit ${status}, wanted ${code} and '${pattern}'\n${out}${err}")
  endif()
  if(NOT before STREQUAL after)
    message(FATAL_ERROR "objects ${ARGN} changed a file")
  endif()
endfunction()

set(first "
extern \"C\" int printf(const char*, ...);
static int calls = 0;
static int twice(int x) { return x * 2; }
int count() { return ++calls; }
int first(int x) { return twice(x) + count(); }
")
set(second "
int count();
extern \"C\" int printf(const char*, ...);
struct Shape { virtual ~Shape() {} virtual double size() const = 0; };
struct Square : Shape { double side; Square(double s) : side(s) {} double size() const { return side * side; } };
double second(double x) { Square s(x); const Shape& shape = s; return shape.size() + 0.5; }
int third(int x) {
  switch (x) {
    case 0: return printf(\"zero\\n\");
    case 1: return printf(\"one\\n\") + count();
    case 2: return 17;
    case 3: return printf(\"three %d\\n\", x);
    case 4: return 1234567;
    case 5: return x * 3;
  }
  return 0;
}
")
build(old a "${first}${second}")
build(new a "${first}")
build(new b "${second}")
ask(0 "^SAME  old -> new\nThe machine code of [0-9]+ functions and [0-9]+ variables is the same. [23] of them" old new)  # for Windows, the part of second that runs after an exception has a name of its own

string(REPLACE "three %d" "three  %d" spoiled "${second}")
build(text a "${first}")
build(text b "${spoiled}")
ask(1 "DIFFERENT  old -> text.*Differences \\(1\\)\n[^\n]*third[^\n]*\n[^\n]*a.o(bj)? -> [^\n]*b.o(bj)?\n[^\n]*three %d" old text)

string(REPLACE "1234567" "1234568" spoiled "${second}")
build(number a "${first}")
build(number b "${spoiled}")
ask(1 "Differences \\(1\\)\n[^\n]*third" old number)

# What the text of the code does not show: the same struct is packed in one file and not in the other one.
set(member "struct P { char a; int b; };\n#pragma pack(pop)\nint get(P* p) { return p->b; }\n")
build(packed a "#pragma pack(push, 1)\n${member}")
build(loose b "#pragma pack(push, 8)\n${member}")
ask(1 "Differences \\(1\\)\n[^\n]*get" packed loose)

# A variable that all files share is one in each file after the move, and the text of the functions is the same.
set(variable "int shared_count = 3;\nint a() { return ++shared_count; }\n")
build(one a "${variable}")
build(one b "extern int shared_count;\nint b() { return ++shared_count; }\n")
build(two a "static ${variable}")
build(two b "static int shared_count = 3;\nint b() { return ++shared_count; }\n")
ask(1 "variable [^\n]*shared_count[^\n]* is shared by other functions" one two)
ask(1 "variable [^\n]*shared_count[^\n]* is shared by other functions" two one)
set(body "count_up() { static int n; return ++n; }\n")
foreach(k 1 2)
  build(inline ${k} "inline int ${body}int use${k}() { return count_up(); }\n")
  build(static ${k} "static int ${body}int use${k}() { return count_up(); }\n")
endforeach()
ask(1 "variable [^\n]*n[^\n]* was one for all object files, and several have their own now" inline static)
ask(1 "variable [^\n]*n[^\n]* is one for all object files now, and several had their own" static inline)

# The address of a function that is in another file now
set(target "int target(int x) { return x + 1; }\n")
set(give "int target(int);\nvoid take(int, int (*)(int), int);\nvoid give() { take(5, target, 6); }\n")
build(near a "${target}${give}")
build(far a "${target}")
build(far b "${give}")
ask(0 "^SAME.* 1 of them went" near far)

# A file that only has the name of an object file
build(whole a "int whole() { return 1; }\n")
build(partly a "int whole() { return 1; }\n")
file(WRITE "${WORK}/whole/model.obj" "v 1.0 2.0 3.0\n")
ask(0 "^SAME" whole partly)
foreach(name empty.o empty.obj)
  file(WRITE "${WORK}/whole/${name}" "")
  ask(2 "^CANNOT TELL.*Could not read .1.[^a-z]*old ${name}[^a-z]*it is not an object file" whole partly)
  file(REMOVE "${WORK}/whole/${name}")
endforeach()

# static alone changes nothing.
build(open a "${variable}")
build(closed a "static ${variable}")
ask(0 "^SAME" open closed)

# Nothing in the file uses this variable, only its section says that each thread has its own.
build(thread a "thread_local int per_thread = 5;\n")
build(all a "int per_thread = 5;\n")
ask(1 "variable [^\n]*per_thread" thread all)

# The number of a line that nothing but the debug information gives away
if(NOT MSVC)
  set(log "void log_it(int line);\nint work(int x) {\n  if (x > 5) log_it(__LINE__);\n  return x;\n}\n")
  build(line-old a "${log}")
  build(line-new b "\n\n\n${log}")
  ask(1 "Differences \\(1\\)\n[^\n]*work[^\n]*\n[^\n]*\n[^\n]*" line-old line-new)
  build(debug-old a "${log}" -g)
  build(debug-new b "\n\n\n${log}" -g)
  ask(0 "SAME.*The same but for[^\n]*\\(1\\)\n[^\n]*work[^\n]*\n[^\n]*a.o -> [^\n]*b.o\n *line 3, now 6" debug-old debug-new)
endif()

# Not every file is one to read.
file(WRITE "${WORK}/none/a.txt" "no object")
file(WRITE "${WORK}/none/lib.a" "!<arch>\n")
ask(2 "CANNOT TELL  none -> new\nThere are no object files in none.\n\nNot read: 1 library file" none new)
if(NOT MSVC)
  file(COPY "${WORK}/new/" DESTINATION "${WORK}/cut")
  # An ELF or Mach-O file that ends too early
  file(READ "${WORK}/new/sub dir/a.o" some LIMIT 40 HEX)
  if(some MATCHES "^7f454c46")
    execute_process(COMMAND head -c 200 "${WORK}/new/sub dir/a.o" OUTPUT_FILE "${WORK}/cut/sub dir/c.o")
    ask(2 "CANNOT TELL  old -> cut\nSome object files could not be read. The machine code in the others is the same.*c.o\n *it is broken or cut off" old cut)
  endif()
endif()
file(COPY "${WORK}/old/" DESTINATION "${WORK}/both/old")
file(COPY "${WORK}/new/" DESTINATION "${WORK}/both/new")
ask(2 "is inside of it" both both/new)
ask(2 "is inside of it" old old)
ask(2 "missing is not there" old missing)
ask(2 "unknown option --what" --what old new)
ask(2 "usage: rsmovedonly objects" old)
ask(0 "usage: rsmovedonly objects" --help)
