// FabBASIC program checker, run on the host by tools/build_basic_docs.py
//
// Usage: fabbasic_check [-c] program.bas natives.txt
//   -c           compile only
//   natives.txt  library commands added as stubs (they do nothing and return 0), one "NAME min max flags" per line
//
// Exit code: 0 = OK, 2 = compile error, 3 = runtime error (the message is printed on stdout)
//
// Build: c++ -std=gnu++17 -DFABBASIC_HOST -Icomponents/fabgl/src/scripting tools/fabbasic_check.cpp
//        components/fabgl/src/scripting/fabbasic.cpp -o fabbasic_check

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fabbasic.h"


static bool stubNative(fabgl::FabBasic *, fabgl::BasicValue *, int, fabgl::BasicValue & result, void *)
{
  result = 0;
  return true;
}


int main(int argc, char ** argv)
{
  bool compileOnly = false;
  int argi = 1;
  if (argi < argc && strcmp(argv[argi], "-c") == 0) {
    compileOnly = true;
    ++argi;
  }
  if (argc - argi < 2) {
    fprintf(stderr, "usage: fabbasic_check [-c] program.bas natives.txt\n");
    return 1;
  }

  FILE * f = fopen(argv[argi], "rb");
  if (!f) {
    perror(argv[argi]);
    return 1;
  }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  char * source = (char *) malloc(size + 1);
  size = fread(source, 1, size, f);
  source[size] = 0;
  fclose(f);

  fabgl::FabBasic basic;

  FILE * nf = fopen(argv[argi + 1], "r");
  if (!nf) {
    perror(argv[argi + 1]);
    return 1;
  }
  char name[32];
  int minArgs, maxArgs, flags;
  while (fscanf(nf, "%31s %d %d %d", name, &minArgs, &maxArgs, &flags) == 4)
    basic.addNative(name, stubNative, minArgs, maxArgs, flags, nullptr);
  fclose(nf);

  if (!basic.compile(source)) {
    printf("compile error, line %d column %d: %s\n", basic.errorLine(), basic.errorColumn(), basic.errorMessage());
    return 2;
  }
  if (!compileOnly && basic.run() == fabgl::BasicResult::Error) {
    printf("runtime error, line %d: %s\n", basic.errorLine(), basic.errorMessage());
    return 3;
  }
  free(source);
  return 0;
}
