// Host tool of tools/build_cpusim_docs.py: the assembler and the machine of the CPU Simulator app on the computer.
//
//   cpusim_check dump            instructions, registers and flags of every CPU
//   cpusim_check batch <file>    executes the records of the file, a JSON object per record on stdout
//
// A record: "\x01<mode> <cpu> [keys]\n" and the text. Modes:
//   asm     assembles the text: address, machine code and error of every line
//   run     assembles and runs it: how it ended, console, registers, contents of the labels
//   step    executes it up to the line that starts with '>' (or the last instruction), tells what that line changed
//   trace   executes it (at most 400 instructions), tells what every line changed the first time it was executed
//   forms   every line is an instruction, assembled alone: machine code and clock cycles

#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "instructions.h"
#include "machine.h"

// what the library and ESP-IDF give to the CPU cores
__thread uint64_t emu_cpuCycles;
extern "C" {
  void * heap_caps_malloc(size_t n, uint32_t)           { return malloc(n); }
  void * heap_caps_calloc(size_t a, size_t b, uint32_t) { return calloc(a, b); }
  void heap_caps_free(void * p)                         { free(p); }
}

static Assembler as;
static Machine   m;

typedef std::vector<std::string> Lines;

static std::string js(std::string const & s)
{
  std::string r = "\"";
  for (unsigned char c : s) {
    char b[8];
    if (c == '"' || c == '\\') { r += '\\'; r += c; }
    else if (c < 32 || c > 126) { snprintf(b, sizeof(b), "\\u%04x", c); r += b; }
    else r += c;
  }
  return r + "\"";
}

static int assemble(Lines & lines)
{
  as.setCPU(m.CPU());
  return as.assemble([](void * ctx, int i, int * n) -> char const * {
    auto & l = (*(Lines *) ctx)[i];
    *n = l.size();
    return l.c_str();
  }, &lines, lines.size());
}

static std::string code(int i)
{
  std::string r;
  char b[4];
  for (int k = 0; k < as.line(i).length; ++k) {
    snprintf(b, sizeof(b), "%02X", as.image()[(as.line(i).address + k) & 0xFFFF]);
    r += b;
  }
  return r;
}

static std::string errors()
{
  std::string r = "[";
  for (int i = 0; i < as.linesCount(); ++i)
    if (as.line(i).error)
      r += (r.size() > 1 ? "," : "") + ("[" + std::to_string(i) + "," + js(as.line(i).error) + "]");
  return r + "]";
}

static void doAsm(Lines & lines)
{
  assemble(lines);
  printf("{\"errors\":%s,\"size\":%d,\"lines\":[", errors().c_str(), as.codeSize());
  for (int i = 0; i < as.linesCount(); ++i)
    printf("%s[%d,\"%s\",%d]", i ? "," : "", as.line(i).address, code(i).c_str(), as.line(i).code);
  printf("]}\n");
}

static void doRun(Lines & lines, char const * keys)
{
  static char const * const Names[] = { "timeout", "breakpoint", "reached", "finished", "halted", "fault" };
  if (assemble(lines)) {
    printf("{\"errors\":%s}\n", errors().c_str());
    return;
  }
  m.reset(as);
  for (char const * p = keys; *p; ) {
    char * end;
    m.pressKey(strtol(p, &end, 10));
    p = *end ? end + 1 : end;
  }
  StopReason r = StopReason::None;
  for (int i = 0; i < 40 && r == StopReason::None; ++i)
    r = m.run(100000, UINT32_MAX);
  printf("{\"errors\":[],\"size\":%d,\"end\":\"%s\",\"message\":%s,\"instructions\":%llu,\"cycles\":%llu,\"console\":%s,\"regs\":{", as.codeSize(),
         Names[(int) r], js(m.message()).c_str(), (unsigned long long) m.instructions(), (unsigned long long) m.cycles(), js(m.console()).c_str());
  uint32_t v[Machine::MaxRegisters];
  m.getRegisters(v);
  for (int i = 0; i < Machine::registersCount(m.CPU()); ++i)
    printf("%s%s:%u", i ? "," : "", js(Machine::registerInfo(m.CPU(), i).name).c_str(), v[i]);
  printf("},\"labels\":{");
  bool first = true;
  for (auto const & s : as.symbols())
    if (s.label && s.value >= 0 && s.value < 65532) {
      auto p = m.memory() + s.value;
      printf("%s%s:[%d,%d,%d,%d]", first ? "" : ",", js(s.name).c_str(), p[0], p[1], p[2], p[3]);
      first = false;
    }
  int pixels = 0;
  for (int i = 0; i < 1024; ++i)
    pixels += m.memory()[ScreenAddress + i] != 0;
  printf("},\"pixels\":%d,\"leds\":%d}\n", pixels, m.memory()[DeviceLEDS]);
}

// executes the next instruction, of the line target, and writes what it changed
static StopReason stepLine(int target)
{
  uint32_t before[Machine::MaxRegisters], now[Machine::MaxRegisters];
  m.getRegisters(before);
  StopReason const r = m.step();
  m.getRegisters(now);
  printf("\"message\":%s,\"regs\":[", js(r == StopReason::Fault || r == StopReason::Halted ? m.message() : "").c_str());
  CPUType const cpu = m.CPU();
  int const flags = Machine::registerIndex(cpu, RegisterKind::Flags);
  bool first = true;
  for (int i = 0; i < Machine::registersCount(cpu); ++i) {
    auto const & info = Machine::registerInfo(cpu, i);
    if (now[i] != before[i] && i != flags && info.kind != RegisterKind::PC && strcmp(info.name, "R") && strcmp(info.name, "SSP")) {
      printf("%s[%s,%d,%u,%u]", first ? "" : ",", js(info.name).c_str(), info.bits, before[i], now[i]);
      first = false;
    }
  }
  printf("],\"mem\":[");
  first = true;
  for (auto const & c : m.changes())
    if (c.address != DeviceTICKS && c.address != DeviceRND) {
      auto l = as.labelAt(c.address);
      printf("%s[%u,%d,%d,%s]", first ? "" : ",", c.address, c.oldValue, m.memory()[c.address], js(l ? l->name : "").c_str());
      first = false;
    }
  printf("],\"flags\":[");
  first = true;
  for (int i = 0; i < Machine::flagsCount(cpu); ++i) {
    auto const & f = Machine::flagInfo(cpu, i);
    printf("%s[\"%c\",%d,%d]", first ? "" : ",", f.letter, before[flags] >> f.bit & 1, now[flags] >> f.bit & 1);
    first = false;
  }
  uint32_t const pc = m.programCounter();
  auto l = as.labelAt(pc);
  int const added = m.consoleAdded();
  printf("],\"jump\":%d,\"pc\":%u,\"label\":%s,\"console\":%s", pc != as.line(target).address + as.line(target).length, pc, js(l ? l->name : "").c_str(),
         js(added > 0 ? m.console().substr(m.console().size() - added) : "").c_str());
  return r;
}

static void doStep(Lines & lines)
{
  int target = -1;
  for (int i = 0; i < (int) lines.size(); ++i)
    if (lines[i][0] == '>') {
      lines[i][0] = ' ';
      target = i;
    }
  if (assemble(lines)) {
    printf("{\"errors\":%s}\n", errors().c_str());
    return;
  }
  for (int i = as.linesCount() - 1; i >= 0 && target < 0; --i)
    if (as.line(i).code)
      target = i;
  m.reset(as);
  uint32_t const address = as.line(target).address;
  int steps = 0;
  while (m.programCounter() != address && steps++ < 2000)
    if (m.step() != StopReason::None)
      break;
  if (m.programCounter() != address) {
    printf("{\"errors\":[[%d,\"never executed: %s\"]]}\n", target, m.message());
    return;
  }
  printf("{\"errors\":[],");
  stepLine(target);
  printf("}\n");
}

static void doTrace(Lines & lines)
{
  if (assemble(lines)) {
    printf("{\"errors\":%s}\n", errors().c_str());
    return;
  }
  m.reset(as);
  std::vector<bool> seen(as.linesCount());
  printf("{\"errors\":[],\"lines\":[");
  for (int i = 0, n = 0; i < 400; ++i) {
    int const line = as.lineAt(m.programCounter());
    if (line < 0)
      break;
    StopReason r;
    if (seen[line])
      r = m.step();
    else {
      seen[line] = true;
      printf("%s{\"line\":%d,", n++ ? "," : "", line);
      r = stepLine(line);
      printf("}");
    }
    if (r != StopReason::None)
      break;
  }
  printf("]}\n");
}

static void doForms(Lines & lines)
{
  CPUType const cpu = m.CPU();
  bool const x86 = cpu == CPUType::I8086 || cpu == CPUType::I80286;
  printf("[");
  for (int n = 0; n < (int) lines.size(); ++n) {
    Lines p = { "        ORG 1000h", "        " + lines[n], "        NOP", "label:  NOP" };
    if (n)
      printf(",");
    if (assemble(p)) {
      printf("{\"error\":%s}", js(as.line(as.firstError()).error).c_str());
      continue;
    }
    // clock cycles: with different flags and counters
    int lo = 1 << 30, hi = 0;
    if (!x86)
      for (int variant = 0; variant < 6; ++variant) {
        m.reset(as);
        for (int i = 0; i < 65536 - 16; i += cpu == CPUType::MC68000 && i < 256 ? 4 : 256)
          if (cpu == CPUType::MC68000 && i >= 16 && i < 256)
            m.poke(i + 2, 0x20);
        if (cpu != CPUType::MC68000)
          m.poke(0xFFFF, 0x20);
        for (int i = 0; i < Machine::registersCount(cpu); ++i) {
          auto const & info = Machine::registerInfo(cpu, i);
          if (info.kind == RegisterKind::General) {
            uint32_t v = info.bits == 8 ? (variant / 2 == 2 ? 0xFF : 0x20) : 0x2000;
            if (!strcmp(info.name, "BC"))
              v = variant / 2 == 0 ? 0x0101 : (variant / 2 == 1 ? 0x0001 : 0x2003);
            else if (info.name[0] == 'D' && cpu == CPUType::MC68000)
              v = (variant / 2 + 1) * 2;     // even: also an index of words
            m.setRegister(i, v);
          } else if (info.kind == RegisterKind::Flags)
            m.setRegister(i, cpu == CPUType::MC68000 ? 0x2700 | (variant & 1 ? 0x1F : 0) : (variant & 1 ? (cpu <= CPUType::MOS65C02 ? 0xF7 : 0xFF) : 0));
        }
        m.step();
        int const c = m.cycles();
        if (c) {
          lo = std::min(lo, c);
          hi = std::max(hi, c);
        }
      }
    printf("{\"code\":\"%s\",\"lo\":%d,\"hi\":%d}", code(1).c_str(), hi ? lo : 0, hi);
  }
  printf("]\n");
}

static void dump()
{
  printf("{");
  for (int c = 0; c < CPUTypesCount; ++c) {
    auto cpu = (CPUType) c;
    printf("%s\"%s\":{\"name\":%s,\"instructions\":[", c ? "," : "", cpuInfo(cpu).id, js(cpuInfo(cpu).name).c_str());
    for (int i = 0; i < instructionsCount(cpu); ++i) {
      auto const & ins = instruction(cpu, i);
      printf("%s[%s,%s,%s]", i ? "," : "", js(ins.name).c_str(), js(ins.flags).c_str(), js(ins.text).c_str());
    }
    printf("],\"registers\":[");
    for (int i = 0; i < Machine::registersCount(cpu); ++i)
      printf("%s[%s,%d]", i ? "," : "", js(Machine::registerInfo(cpu, i).name).c_str(), Machine::registerInfo(cpu, i).bits);
    printf("],\"flags\":[");
    for (int i = 0; i < Machine::flagsCount(cpu); ++i)
      printf("%s[\"%c\",%d,%s]", i ? "," : "", Machine::flagInfo(cpu, i).letter, Machine::flagInfo(cpu, i).bit, js(Machine::flagInfo(cpu, i).name).c_str());
    printf("]}");
  }
  printf("}\n");
}

int main(int argc, char ** argv)
{
  if (!as.begin() || !m.begin())
    return 1;
  if (argc == 2 && !strcmp(argv[1], "dump")) {
    dump();
    return 0;
  }
  if (argc != 3 || strcmp(argv[1], "batch"))
    return 2;
  std::ifstream in(argv[2], std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  std::string const all = ss.str();
  for (size_t pos = 0; pos < all.size(); ) {
    size_t end = all.find('\x01', pos + 1);
    if (end == all.npos)
      end = all.size();
    std::stringstream rec(all.substr(pos + 1, end - pos - 1));
    pos = end;
    std::string head, mode, id, keys, line;
    std::getline(rec, head);
    std::stringstream(head) >> mode >> id >> keys;
    Lines lines;
    while (std::getline(rec, line))
      lines.push_back(line);
    for (int c = 0; c < CPUTypesCount; ++c)
      if (id == cpuInfo((CPUType) c).id)
        m.setCPU((CPUType) c);
    if (mode == "asm")        doAsm(lines);
    else if (mode == "run")   doRun(lines, keys.c_str());
    else if (mode == "step")  doStep(lines);
    else if (mode == "trace") doTrace(lines);
    else if (mode == "forms") doForms(lines);
    else return 3;
  }
  return 0;
}
