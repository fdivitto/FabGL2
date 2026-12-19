/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <strings.h>
#include <time.h>
#include <math.h>
#include <new>

#include "fabbasic.h"


#ifdef FABBASIC_HOST
  // host build (tests): plain malloc and gettimeofday
  #include <sys/time.h>
  static void * basicAlloc(size_t size)  { return malloc(size); }
  static int64_t basicMicros()           { struct timeval tv; gettimeofday(&tv, nullptr); return (int64_t) tv.tv_sec * 1000000 + tv.tv_usec; }
#else
  #include "esp_heap_caps.h"
  #include "esp_timer.h"
  // big strings and arrays go to PSRAM when available
  static void * basicAlloc(size_t size)
  {
    if (size > 512)
      return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    return malloc(size);
  }
  static int64_t basicMicros()           { return esp_timer_get_time(); }
#endif


namespace fabgl {



////////////////////////////////////////////////////////////////////////////////////////////////////
// BasicValue


struct BasicString {
  int32_t refs;
  int32_t length;
  char    data[1];
};


// declared types of variables, parameters, function results, fields and array elements
enum VarType : uint8_t {
  VT_ANY,       // takes the type of the assigned value
  VT_INT,       // also INT32
  VT_FLOAT,
  VT_STRING,
  VT_INT8,
  VT_UINT8,
  VT_INT16,
  VT_UINT16,
  VT_UINT32,
  VT_CHAR,      // string of at most one character
  VT_STRUCT = 32,   // VT_STRUCT + index in m_types
};


static const struct {
  char const * name;
  uint8_t      type;
} VarTypeNames[] = {
  { "ANY",    VT_ANY },    { "INTEGER", VT_INT },   { "FLOAT",  VT_FLOAT },  { "STRING", VT_STRING },
  { "INT8",   VT_INT8 },   { "UINT8",   VT_UINT8 }, { "INT16",  VT_INT16 },  { "UINT16", VT_UINT16 },
  { "INT32",  VT_INT },    { "UINT32",  VT_UINT32 }, { "CHAR",  VT_CHAR },
};


static const int MaxStructTypes = 255 - VT_STRUCT;


struct BasicArray {
  int32_t    refs;
  int32_t    count;
  int32_t    dims;
  int32_t    sizes[4];
  int32_t    elemType;    // declared type of the elements (VarType), VT_ANY = any value
  BasicValue items[1];    // numbers and characters with a declared type are packed here instead (see packedSize())

  template <typename T> T * packed() { return (T *) (void *) items; }
};


struct BasicStruct {
  int32_t    refs;
  int32_t    count;       // fields
  int32_t    type;        // index in FabBasic::m_types
  BasicValue fields[1];
};


// bytes of an array element of a declared type, 0 = the elements are BasicValue
static int packedSize(int type)
{
  switch (type) {
    case VT_INT8:
    case VT_UINT8:
    case VT_CHAR:
      return 1;
    case VT_INT16:
    case VT_UINT16:
      return 2;
    case VT_INT:
    case VT_UINT32:
    case VT_FLOAT:
      return 4;
    default:
      return 0;
  }
}


static BasicArray * newBasicArray(int dimensions, int const * sizes, int type)
{
  if (dimensions < 1 || dimensions > 4)
    return nullptr;
  int64_t count = 1;
  for (int i = 0; i < dimensions; ++i) {
    if (sizes[i] < 0)
      return nullptr;
    count *= sizes[i];
    if (count > 0x1000000)
      return nullptr;
  }
  int psize = packedSize(type);
  size_t itemSize = psize ? psize : sizeof(BasicValue);
  auto a = (BasicArray *) basicAlloc(sizeof(BasicArray) + (size_t) count * itemSize);
  if (!a)
    return nullptr;
  a->refs     = 1;
  a->count    = (int) count;
  a->dims     = dimensions;
  a->elemType = type;
  for (int i = 0; i < 4; ++i)
    a->sizes[i] = i < dimensions ? sizes[i] : 1;
  if (psize)
    memset((void *) a->items, 0, (size_t) count * psize);
  else
    for (int i = 0; i < count; ++i)
      new (&a->items[i]) BasicValue();
  return a;
}


static BasicString * newBasicString(int length)
{
  auto s = (BasicString *) basicAlloc(sizeof(BasicString) + length);
  if (s) {
    s->refs   = 1;
    s->length = length;
    s->data[length] = 0;
  }
  return s;
}


BasicValue::BasicValue(char const * value)
  : BasicValue(value, value ? (int) strlen(value) : 0)
{
}


BasicValue::BasicValue(char const * value, int length)
  : m_type(BasicType::String)
{
  m_string = newBasicString(length);
  if (m_string) {
    if (length)
      memcpy(m_string->data, value, length);
  } else {
    m_type = BasicType::Int;
    m_int  = 0;
  }
}


BasicValue::BasicValue(BasicValue const & value)
  : m_type(value.m_type)
{
  m_bits = value.m_bits;
  if (m_type == BasicType::String)
    ++m_string->refs;
  else if (m_type == BasicType::Array)
    ++m_array->refs;
  else if (m_type == BasicType::Struct)
    ++m_struct->refs;
}


BasicValue BasicValue::fromUnsigned(uint32_t value)
{
  BasicValue r;
  r.m_uint = value;
  if (value > 0x7fffffff)
    r.m_type = BasicType::UInt;
  return r;
}


BasicValue & BasicValue::operator=(BasicValue const & value)
{
  if (this != &value) {
    if (value.m_type == BasicType::String)
      ++value.m_string->refs;
    else if (value.m_type == BasicType::Array)
      ++value.m_array->refs;
    else if (value.m_type == BasicType::Struct)
      ++value.m_struct->refs;
    if (m_type >= BasicType::String)
      release();
    m_type = value.m_type;
    m_bits = value.m_bits;
  }
  return *this;
}


BasicValue & BasicValue::operator=(BasicValue && value)
{
  if (this != &value) {
    if (m_type >= BasicType::String)
      release();
    m_type = value.m_type;
    m_bits = value.m_bits;
    value.m_type = BasicType::Int;
  }
  return *this;
}


void BasicValue::release()
{
  if (m_type == BasicType::String) {
    if (--m_string->refs == 0)
      free(m_string);
  } else if (m_type == BasicType::Array) {
    if (--m_array->refs == 0) {
      if (!packedSize(m_array->elemType))
        for (int i = 0; i < m_array->count; ++i)
          m_array->items[i].~BasicValue();
      free(m_array);
    }
  } else if (m_type == BasicType::Struct) {
    if (--m_struct->refs == 0) {
      for (int i = 0; i < m_struct->count; ++i)
        m_struct->fields[i].~BasicValue();
      free(m_struct);
    }
  }
  m_type = BasicType::Int;
}


int BasicValue::toInt() const
{
  switch (m_type) {
    case BasicType::Int:
    case BasicType::UInt:
      return m_int;
    case BasicType::Float:
      if (m_float >= 2147483647.0f)
        return 2147483647;
      if (m_float <= -2147483648.0f)
        return (int) 0x80000000;
      return (int) m_float;
    default:
      return 0;
  }
}


int64_t BasicValue::toInt64() const
{
  switch (m_type) {
    case BasicType::Int:   return m_int;
    case BasicType::UInt:  return m_uint;
    case BasicType::Float: return toInt();
    default:               return 0;
  }
}


// Int, UInt or (when it doesn't fit in 32 bits) Float
static BasicValue fromInt64(int64_t value)
{
  if (value >= INT32_MIN && value <= INT32_MAX)
    return BasicValue((int) value);
  if (value > 0 && value <= UINT32_MAX)
    return BasicValue::fromUnsigned((uint32_t) value);
  return BasicValue((float) value);
}


float BasicValue::toFloat() const
{
  switch (m_type) {
    case BasicType::Int:   return (float) m_int;
    case BasicType::UInt:  return (float) m_uint;
    case BasicType::Float: return m_float;
    default:               return 0.0f;
  }
}


char const * BasicValue::str() const
{
  return m_type == BasicType::String ? m_string->data : "";
}


int BasicValue::strLength() const
{
  return m_type == BasicType::String ? m_string->length : 0;
}


char * BasicValue::strData()
{
  return m_type == BasicType::String ? m_string->data : nullptr;
}


int BasicValue::format(char * buffer, int size) const
{
  int len = 0;
  switch (m_type) {
    case BasicType::Int:
      len = snprintf(buffer, size, "%d", (int) m_int);
      break;
    case BasicType::UInt:
      len = snprintf(buffer, size, "%u", (unsigned) m_uint);
      break;
    case BasicType::Float:
    {
      float f = m_float;
      if (isnan(f))
        len = snprintf(buffer, size, "NaN");
      else if (isinf(f))
        len = snprintf(buffer, size, f > 0 ? "Inf" : "-Inf");
      else if (fabsf(f) < 1e9f && f == (float)(int32_t) f)
        len = snprintf(buffer, size, "%d", (int)(int32_t) f);
      else
        len = snprintf(buffer, size, "%.7g", (double) f);
      break;
    }
    case BasicType::String:
      len = snprintf(buffer, size, "%s", m_string->data);
      break;
    case BasicType::Array:
      len = snprintf(buffer, size, "[array of %d]", (int) m_array->count);
      break;
    case BasicType::Struct:
      len = snprintf(buffer, size, "{structure}");
      break;
  }
  return len < size ? len : size - 1;
}


int BasicValue::count() const
{
  return m_type == BasicType::Array ? m_array->count : 0;
}


BasicValue BasicValue::item(int index) const
{
  switch (m_array->elemType) {
    case VT_INT:    return BasicValue((int) m_array->packed<int32_t>()[index]);
    case VT_FLOAT:  return BasicValue(m_array->packed<float>()[index]);
    case VT_INT8:   return BasicValue((int) m_array->packed<int8_t>()[index]);
    case VT_UINT8:  return BasicValue((int) m_array->packed<uint8_t>()[index]);
    case VT_INT16:  return BasicValue((int) m_array->packed<int16_t>()[index]);
    case VT_UINT16: return BasicValue((int) m_array->packed<uint16_t>()[index]);
    case VT_UINT32: return fromUnsigned(m_array->packed<uint32_t>()[index]);
    case VT_CHAR:
    {
      char c = m_array->packed<char>()[index];
      return BasicValue(&c, c ? 1 : 0);
    }
    default:
      return m_array->items[index];
  }
}


void BasicValue::setItem(int index, BasicValue const & value)
{
  switch (m_array->elemType) {
    case VT_INT:
    case VT_UINT32:
      m_array->packed<int32_t>()[index] = value.toInt();
      break;
    case VT_FLOAT:
      m_array->packed<float>()[index] = value.toFloat();
      break;
    case VT_INT8:
    case VT_UINT8:
      m_array->packed<uint8_t>()[index] = (uint8_t) value.toInt();
      break;
    case VT_INT16:
    case VT_UINT16:
      m_array->packed<uint16_t>()[index] = (uint16_t) value.toInt();
      break;
    case VT_CHAR:
      m_array->packed<char>()[index] = value.isString() ? value.str()[0] : (char) value.toInt();
      break;
    default:
      m_array->items[index] = value;
      break;
  }
}


int BasicValue::dimensions() const
{
  return m_type == BasicType::Array ? m_array->dims : 0;
}


int BasicValue::dimensionSize(int dim) const
{
  return m_type == BasicType::Array && dim >= 0 && dim < m_array->dims ? m_array->sizes[dim] : 0;
}


BasicValue BasicValue::newArray(int dimensions, int const * sizes, bool emptyStrings)
{
  BasicValue r;
  auto a = newBasicArray(dimensions, sizes, VT_ANY);
  if (!a)
    return r;
  if (emptyStrings && a->count > 0) {
    // all elements share one empty string
    BasicValue empty("");
    for (int i = 0; i < a->count; ++i)
      a->items[i] = empty;
  }
  r.m_type  = BasicType::Array;
  r.m_array = a;
  return r;
}


BasicValue BasicValue::newString(int length)
{
  BasicValue r;
  auto s = newBasicString(length);
  if (s) {
    memset(s->data, ' ', length);
    r.m_type   = BasicType::String;
    r.m_string = s;
  }
  return r;
}


// BasicValue
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// BasicHost


void BasicHost::write(char const * text, int length)
{
  fwrite(text, 1, length, stdout);
  fflush(stdout);
}


bool BasicHost::readLine(char * buffer, int size)
{
  if (!fgets(buffer, size, stdin)) {
    buffer[0] = 0;
    return false;
  }
  int len = (int) strlen(buffer);
  while (len > 0 && (buffer[len - 1] == '\n' || buffer[len - 1] == '\r'))
    buffer[--len] = 0;
  return true;
}


void BasicHost::resolvePath(char const * path, char * buffer, int size)
{
  snprintf(buffer, size, "%s", path);
}


static BasicHost s_defaultHost;


// BasicHost
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// tokens


enum : uint8_t {
  T_EOF, T_NL, T_COLON, T_INT, T_UINT, T_FLOAT, T_STR, T_IDENT, T_KW, T_OP,
};


enum : uint8_t {
  O_PLUS, O_MINUS, O_MUL, O_DIV, O_IDIV, O_POW, O_EQ, O_NE, O_LT, O_GT, O_LE, O_GE, O_LPAR, O_RPAR, O_COMMA, O_SEMI,
  O_HASH, O_AMP, O_LBRK, O_RBRK, O_PLUSEQ, O_MINUSEQ, O_MULEQ, O_DIVEQ, O_AMPEQ, O_DOT,
};


enum : uint8_t {
  K_AND, K_ANDALSO, K_AS, K_CALL, K_CASE, K_CLOSE, K_CONST, K_CONTINUE, K_DATA, K_DIM, K_DO, K_ELSE, K_ELSEIF, K_END,
  K_ENDIF, K_EXIT, K_FALSE, K_FOR, K_FOREACH, K_FUNCTION, K_IF, K_INPUT, K_IS, K_LET, K_LINE, K_LOCAL, K_LOOP, K_MOD, K_NEXT,
  K_NOT, K_OPEN, K_OR, K_ORELSE, K_PRINT, K_READ, K_REDIM, K_REPEAT, K_RESTORE, K_RETURN, K_SELECT, K_STEP, K_SUB,
  K_SWAP, K_THEN, K_TO, K_TRUE, K_UNTIL, K_WEND, K_WHILE, K_XOR,
  K_COUNT
};


static char const * const Keywords[K_COUNT] = {
  "AND", "ANDALSO", "AS", "CALL", "CASE", "CLOSE", "CONST", "CONTINUE", "DATA", "DIM", "DO", "ELSE", "ELSEIF", "END",
  "ENDIF", "EXIT", "FALSE", "FOR", "FOREACH", "FUNCTION", "IF", "INPUT", "IS", "LET", "LINE", "LOCAL", "LOOP", "MOD", "NEXT",
  "NOT", "OPEN", "OR", "ORELSE", "PRINT", "READ", "REDIM", "REPEAT", "RESTORE", "RETURN", "SELECT", "STEP", "SUB",
  "SWAP", "THEN", "TO", "TRUE", "UNTIL", "WEND", "WHILE", "XOR",
};


// words with a meaning only in some statements (highlighted as keywords, usable as names)
static char const * const ContextWords[] = { "REM", "EACH", "IN", "OUTPUT", "APPEND", "GRAPHICS", "OFF", "TYPE", "REF" };


struct FabBasic::Token {
  uint8_t  type;
  uint8_t  id;      // keyword or operator; T_STR: 1 = piece of an interpolated string (no quotes);
                    // T_OP O_LPAR: 1 = start of an interpolated string
  uint16_t col;
  int      line;
  int      start;   // offset in the source
  int      len;
  union {
    int32_t ivalue;
    float   fvalue;
  };
};


struct FabBasic::Loop {
  int kind;
  int nameTok;      // unused
};


struct FabBasic::Fixup {
  int  loop;        // index in m_loops
  int  pos;         // position of the 32 bit address to patch
  bool isContinue;
};


// assignable path: variable followed by indexes and fields, name(1).field[2]
struct FabBasic::LValue {
  static const int MaxSteps = 6;
  struct Step {
    int tok;          // position of the bracket (indexes)
    int16_t field;    // field name id, -1 = indexes
    int16_t count;    // freezeLValue(): number of indexes
    int temp;         // freezeLValue(): first hidden variable with the indexes (they are consecutive), -1 = not frozen
  };
  int      ref;       // variable reference
  int      steps;
  int      indexes;   // number of indexes of the last step, set by emitLValuePrefix()
  PathType path;      // type of the whole path, when known
  Step     step[MaxSteps];
};


// variable of "foreach ref v in a" inside the loop: another name of the current element
struct FabBasic::Alias {
  char   name[32];
  int    ref;         // hidden variable: identifies the alias, used as temporary value by the stores
  int    array;       // hidden variable: array, or copy of the string
  int    index;       // hidden variable: position of the element + 1
  LValue source;      // array or string after IN (indexes frozen)
};


enum { LOOP_FOR, LOOP_WHILE, LOOP_DO, LOOP_REPEAT };


static int findKeyword(char const * s, int len)
{
  if (len > 8)
    return -1;
  char up[10];
  for (int i = 0; i < len; ++i)
    up[i] = toupper((unsigned char) s[i]);
  up[len] = 0;
  for (int i = 0; i < K_COUNT; ++i)
    if (strcmp(up, Keywords[i]) == 0)
      return i;
  return -1;
}


static bool isContextWord(char const * s, int len)
{
  for (auto w : ContextWords)
    if ((int) strlen(w) == len && strncasecmp(s, w, len) == 0)
      return true;
  return false;
}


static bool isIdentStart(char c) { return isalpha((unsigned char) c) || c == '_'; }
static bool isIdentChar(char c)  { return isalnum((unsigned char) c) || c == '_'; }


// "#" starts a comment, except where a file number is expected (after PRINT, INPUT, CLOSE, AS, "(" and ",") when a
// digit, a name or "(" follows at once
static bool isFileNumber(char next)
{
  return isIdentChar(next) || next == '(';
}


// parses a number at p: returns the characters taken (0 = not a number)
// isUInt: the value is > 2147483647, ivalue has its 32 bits
static int parseNumber(char const * p, bool * isFloat, bool * isUInt, int32_t * ivalue, float * fvalue)
{
  char const * s = p;
  *isFloat = false;
  *isUInt  = false;
  if (s[0] == '&' && (s[1] == 'H' || s[1] == 'h' || s[1] == 'B' || s[1] == 'b')) {
    int base = (s[1] == 'H' || s[1] == 'h') ? 16 : 2;
    s += 2;
    uint32_t v = 0;
    char const * d = s;
    while (base == 16 ? isxdigit((unsigned char) *s) : (*s == '0' || *s == '1')) {
      v = v * base + (isdigit((unsigned char) *s) ? *s - '0' : toupper((unsigned char) *s) - 'A' + 10);
      ++s;
    }
    if (s == d)
      return 0;
    *ivalue = (int32_t) v;
    *isUInt = v > 0x7fffffff;
    return (int) (s - p);
  }
  if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && isxdigit((unsigned char) s[2])) {
    s += 2;
    uint32_t v = 0;
    while (isxdigit((unsigned char) *s)) {
      v = v * 16 + (isdigit((unsigned char) *s) ? *s - '0' : toupper((unsigned char) *s) - 'A' + 10);
      ++s;
    }
    *ivalue = (int32_t) v;
    *isUInt = v > 0x7fffffff;
    return (int) (s - p);
  }
  if (!isdigit((unsigned char) *s) && !(*s == '.' && isdigit((unsigned char) s[1])))
    return 0;
  int64_t v = 0;
  bool big = false;
  while (isdigit((unsigned char) *s)) {
    v = v * 10 + (*s - '0');
    if (v > 4294967295LL) {
      big = true;
      v = 0;
    }
    ++s;
  }
  if (*s == '.' && isdigit((unsigned char) s[1]))
    *isFloat = true;
  else if (*s == '.' && !isIdentStart(s[1]))
    *isFloat = true;
  if ((*s == 'e' || *s == 'E') && (isdigit((unsigned char) s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit((unsigned char) s[2]))))
    *isFloat = true;
  if (*isFloat || big) {
    char * end;
    *fvalue  = strtof(p, &end);
    *isFloat = true;
    return (int) (end - p);
  }
  *ivalue = (int32_t) (uint32_t) v;
  *isUInt = v > 2147483647;
  return (int) (s - p);
}


// tokens
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// opcodes


enum : uint8_t {
  OP_HALT,
  OP_PUSHI,     // i32
  OP_PUSHI8,    // i8
  OP_PUSHU,     // u32
  OP_PUSHF,     // f32
  OP_PUSHS,     // u16 string
  OP_LOADG,     // u16
  OP_STOREG,    // u16
  OP_LOADL,     // u16
  OP_STOREL,    // u16
  OP_POP,
  OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_IDIV, OP_MOD, OP_POW, OP_CAT,
  OP_AND, OP_OR, OP_XOR,
  OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE,
  OP_NEG, OP_NOT,
  OP_JMP,       // u32
  OP_JZ,        // u32  pop, jump if false
  OP_JNZ,       // u32  pop, jump if true
  OP_JZK,       // u32  jump if false keeping the value, otherwise pop
  OP_JNZK,      // u32  jump if true keeping the value, otherwise pop
  OP_CALL,      // u16 function, u8 argc
  OP_NATIVE,    // u16 native, u8 argc
  OP_RET,
  OP_INDEX,     // u8 n    array or string, i1..in -> value
  OP_STIDX,     // u16 var, u8 n     i1..in, value ->            var(i1..in) = value
  OP_STFIDX,    // u16 field, u8 n   struct, i1..in, value ->    struct.field(i1..in) = value
  OP_FIELD,     // u16 field         struct -> value
  OP_STFIELD,   // u16 field         struct, value ->
  OP_MKSTRUCT,  // u8 type           -> struct
  OP_MKDIM,     // u8 n, u8 type   ub1..ubn -> array (elements of declared type)
  OP_MKARR,     // u16 n   e1..en -> array
  OP_FORTEST,   // u16 var, u16 limit, u16 step, u32 end
  OP_FORNEXT,   // u16 var, u16 limit, u16 step, u32 body
  OP_EACH,      // u16 array, u16 index, u16 var (NO_VAR = none), u32 end
  OP_LDELEM,    // u16 array, u16 index            -> element index - 1 of the array or string
  OP_STELEM,    // u16 array, u16 index, u32 end   array: value ->, jump to end. String: nothing
  OP_PRINT,
  OP_PRINTTAB,
  OP_PRINTNL,
  OP_SETCHAN,
  OP_INPUT,
  OP_INFIELD,   // u8 field, u8 string
  OP_OPEN,
  OP_CLOSE,
  OP_READ,
  OP_RESTORE,
  OP_CONV,      // u8 type   converts the value to the declared type of a variable
};


static const uint16_t REF_LOCAL = 0x8000;
static const uint16_t NO_VAR    = 0xffff;

static const int PRINT_ZONE = 14;


// opcodes
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// FabBasic


FabBasic::FabBasic()
  : m_source(nullptr),
    m_tokPos(0),
    m_pass(0),
    m_curFunc(-1),
    m_coreNatives(0),
    m_usedNativeFlags(0),
    m_immediate(false),
    m_graphicsOff(false),
    m_programCodeSize(0),
    m_programLines(0),
    m_programStrings(0),
    m_programData(0),
    m_host(&s_defaultHost),
    m_globals(nullptr),
    m_globalsCount(0),
    m_stack(nullptr),
    m_stackSize(1024),
    m_sp(0),
    m_frames(nullptr),
    m_maxFrames(256),
    m_fp(0),
    m_pc(0),
    m_instrPC(0),
    m_finished(true),
    m_stopRequest(false),
    m_channel(0),
    m_column(0),
    m_dataPos(0),
    m_rndState(0x12345678),
    m_stopFP(-1),
    m_errorLine(0),
    m_errorCol(0)
{
  m_errorMsg[0] = 0;
  m_empty = BasicValue("");
  for (int i = 0; i < MaxFiles; ++i)
    m_files[i] = nullptr;
  addCoreNatives(this);
  m_coreNatives = (int) m_natives.size();
}


FabBasic::~FabBasic()
{
  clearProgram();
}


void FabBasic::setHost(BasicHost * host)
{
  m_host = host ? host : &s_defaultHost;
}


bool FabBasic::addNative(char const * name, BasicNativeFunc func, int minArgs, int maxArgs, uint8_t flags, void * context)
{
  Native n = { };
  int len = (int) strlen(name);
  if (len >= (int) sizeof(n.name))
    return false;
  for (int i = 0; i <= len; ++i)
    n.name[i] = toupper((unsigned char) name[i]);
  n.func    = func;
  n.context = context;
  n.minArgs = minArgs;
  n.maxArgs = maxArgs;
  n.flags   = flags;
  for (auto & e : m_natives)
    if (strcmp(e.name, n.name) == 0) {
      e = n;
      return true;
    }
  m_natives.push_back(n);
  return true;
}


void FabBasic::clearProgram()
{
  closeFiles();
  delete [] m_globals;
  m_globals = nullptr;
  m_globalsCount = 0;
  delete [] m_stack;
  m_stack = nullptr;
  delete [] m_frames;
  m_frames = nullptr;
  m_code.clear();
  m_lines.clear();
  m_strings.clear();
  m_data.clear();
  m_globalNames.clear();
  m_types.clear();
  m_fieldNames.clear();
  m_funcs.clear();
  m_tokens.clear();
  m_tokens.shrink_to_fit();
  m_locals.clear();
  m_loops.clear();
  m_fixups.clear();
  m_finished = true;
  m_sp = 0;
  m_fp = 0;
}


void FabBasic::closeFiles()
{
  for (int i = 0; i < MaxFiles; ++i)
    if (m_files[i]) {
      fclose(m_files[i]);
      m_files[i] = nullptr;
    }
}


void FabBasic::setError(char const * format, ...)
{
  va_list ap;
  va_start(ap, format);
  vsnprintf(m_errorMsg, sizeof(m_errorMsg), format, ap);
  va_end(ap);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// lexer


// character at q, 0 at the limit (limit = nullptr: zero terminated text)
static inline char chAt(char const * q, char const * limit)
{
  return (limit && q >= limit) ? 0 : *q;
}


static char const * scanBraces(char const * p, char const * limit);


// p at the opening quote: returns the closing quote, nullptr when the string doesn't end on the line.
// "" is a quote, {{ a brace; inside {expression} quotes start nested strings
static char const * scanString(char const * p, char const * limit)
{
  for (++p; chAt(p, limit) && *p != '\n'; ++p) {
    if (*p == '"') {
      if (chAt(p + 1, limit) == '"') {
        ++p;
        continue;
      }
      return p;
    }
    if (*p == '{') {
      if (chAt(p + 1, limit) == '{') {
        ++p;
        continue;
      }
      p = scanBraces(p, limit);
      if (!p)
        return nullptr;
    }
  }
  return nullptr;
}


// p at "{" of an interpolation: returns the matching "}", nullptr if missing
static char const * scanBraces(char const * p, char const * limit)
{
  for (++p; chAt(p, limit) && *p != '\n'; ++p) {
    if (*p == '}')
      return p;
    if (*p == '"') {
      p = scanString(p, limit);
      if (!p)
        return nullptr;
    }
  }
  return nullptr;
}


static bool allowsFileNumber(int type, int id)
{
  if (type == T_KW)
    return id == K_PRINT || id == K_INPUT || id == K_CLOSE || id == K_AS;
  return type == T_OP && (id == O_LPAR || id == O_COMMA);
}


bool FabBasic::tokenize(char const * source)
{
  m_tokens.clear();
  char const * lineStart = source;
  int line = 1;
  return lexRange(source, source, nullptr, line, lineStart);
}


bool FabBasic::lexError(char const * message, int line, int col)
{
  setError("%s", message);
  m_errorLine = line;
  m_errorCol  = col;
  return false;
}


// "text {expr} text" -> ( "text" & (expr) & "text" ): body..bodyEnd = the characters between the quotes
bool FabBasic::lexString(char const * source, char const * body, char const * bodyEnd, int line, char const * lineStart)
{
  auto addOp = [&](uint8_t id, char const * at, uint8_t flag) {
    Token o = { };
    o.type   = T_OP;
    o.id     = id;
    o.len    = 1;
    o.line   = line;
    o.start  = (int) (at - source);
    o.col    = (uint16_t) (at - lineStart + 1);
    o.ivalue = flag;
    m_tokens.push_back(o);
  };
  addOp(O_LPAR, body - 1, 1);
  char const * seg = body;
  while (true) {
    // next "{" not doubled
    char const * b = seg;
    for (; b < bodyEnd; ++b)
      if (*b == '{') {
        if (b + 1 < bodyEnd && b[1] == '{')
          ++b;
        else
          break;
      }
    Token s = { };
    s.type  = T_STR;
    s.id    = 1;
    s.line  = line;
    s.start = (int) (seg - source);
    s.len   = (int) (b - seg);
    s.col   = (uint16_t) (seg - lineStart + 1);
    m_tokens.push_back(s);
    if (b >= bodyEnd)
      break;
    char const * e = scanBraces(b, bodyEnd);
    if (!e)
      return lexError("Missing } in the string", line, (int) (b - lineStart + 1));
    char const * q = b + 1;
    while (q < e && (*q == ' ' || *q == '\t'))
      ++q;
    if (q == e)
      return lexError("Empty {} in the string (write {{ for a {)", line, (int) (b - lineStart + 1));
    addOp(O_AMP, b, 0);
    addOp(O_LPAR, b, 0);
    int l = line;
    char const * ls = lineStart;
    if (!lexRange(source, b + 1, e, l, ls))
      return false;
    addOp(O_RPAR, e, 0);
    addOp(O_AMP, e, 0);
    seg = e + 1;
  }
  addOp(O_RPAR, bodyEnd, 0);
  return true;
}


// end = nullptr: lexes up to the terminating zero and adds T_EOF; otherwise lexes [p, end) (expression inside a string)
bool FabBasic::lexRange(char const * source, char const * p, char const * end, int & line, char const * & lineStart)
{
  while (true) {
    while (*p == ' ' || *p == '\t' || *p == '\r')
      ++p;
    Token t = { };
    t.line  = line;
    t.col   = (uint16_t) (p - lineStart + 1);
    t.start = (int) (p - source);
    char c = (end && p >= end) ? 0 : *p;
    if (c == 0) {
      if (!end) {
        t.type = T_EOF;
        m_tokens.push_back(t);
      }
      break;
    }
    if (c == '#' && !(isFileNumber(p[1]) && !m_tokens.empty() && allowsFileNumber(m_tokens.back().type, m_tokens.back().id)))
      c = '\'';    // comment
    if (end && c == '\'')
      return lexError("Comments are not allowed inside {} of a string", line, t.col);
    if (c == '\n') {
      t.type = T_NL;
      m_tokens.push_back(t);
      ++p;
      ++line;
      lineStart = p;
      continue;
    }
    if (c == '\'') {
      while (*p && *p != '\n')
        ++p;
      continue;
    }
    // line continuation: " _" at the end of the line
    if (c == '_' && (p == source || p[-1] == ' ' || p[-1] == '\t')) {
      char const * q = p + 1;
      while (*q == ' ' || *q == '\t' || *q == '\r')
        ++q;
      if (*q == '\'' || *q == '#')
        while (*q && *q != '\n')
          ++q;
      if (*q == '\n' || *q == 0) {
        p = *q ? q + 1 : q;
        if (*q) {
          ++line;
          lineStart = p;
        }
        continue;
      }
    }
    if (c == ':') {
      t.type = T_COLON;
      t.len  = 1;
      m_tokens.push_back(t);
      ++p;
      continue;
    }
    if (c == '"') {
      char const * close = scanString(p, end);
      if (!close) {
        // a closing quote without the braces: an unclosed {
        char const * q = p + 1;
        while (*q && *q != '\n' && *q != '"')
          ++q;
        return lexError(*q == '"' ? "Missing } in the string" : "String without closing quote", line, t.col);
      }
      p = close + 1;
      t.type = T_STR;
      t.len  = (int) (p - source) - t.start;
      // interpolation: a "{" not doubled
      bool interpolated = false;
      for (char const * q = source + t.start + 1; q < p - 1; ++q)
        if (*q == '{') {
          if (q[1] == '{')
            ++q;
          else {
            interpolated = true;
            break;
          }
        }
      if (interpolated) {
        if (!lexString(source, source + t.start + 1, p - 1, line, lineStart))
          return false;
      } else
        m_tokens.push_back(t);
      continue;
    }
    bool isFloat, isUInt;
    int32_t iv = 0;
    float fv = 0;
    int nlen = parseNumber(p, &isFloat, &isUInt, &iv, &fv);
    if (nlen > 0) {
      t.type = isFloat ? T_FLOAT : isUInt ? T_UINT : T_INT;
      if (isFloat)
        t.fvalue = fv;
      else
        t.ivalue = iv;
      t.len = nlen;
      p += nlen;
      m_tokens.push_back(t);
      continue;
    }
    if (isIdentStart(c)) {
      char const * s = p;
      while (isIdentChar(*p))
        ++p;
      t.len = (int) (p - s);
      if (*p == '$') {
        setError("Names can't end with $: declare a string variable with DIM name AS STRING");
        m_errorLine = line;
        m_errorCol  = t.col + t.len;
        return false;
      }
      // after a "." every word is the name of a field
      bool isField = p - t.len > source && !m_tokens.empty() && m_tokens.back().type == T_OP && m_tokens.back().id == O_DOT;
      if (t.len == 3 && strncasecmp(s, "REM", 3) == 0 && !end && !isField) {
        while (*p && *p != '\n')
          ++p;
        continue;
      }
      if (t.len > 31) {
        setError("Name too long");
        m_errorLine = line;
        m_errorCol  = t.col;
        return false;
      }
      int kw = isField ? -1 : findKeyword(s, t.len);
      if (kw >= 0) {
        t.type = T_KW;
        t.id   = kw;
      } else
        t.type = T_IDENT;
      m_tokens.push_back(t);
      continue;
    }
    // operators
    t.type = T_OP;
    t.len  = 1;
    char n = p[1];
    switch (c) {
      case '+': if (n == '=') { t.id = O_PLUSEQ;  t.len = 2; } else t.id = O_PLUS;  break;
      case '-': if (n == '=') { t.id = O_MINUSEQ; t.len = 2; } else t.id = O_MINUS; break;
      case '*': if (n == '=') { t.id = O_MULEQ;   t.len = 2; } else t.id = O_MUL;   break;
      case '/': if (n == '=') { t.id = O_DIVEQ;   t.len = 2; } else t.id = O_DIV;   break;
      case '&': if (n == '=') { t.id = O_AMPEQ;   t.len = 2; } else t.id = O_AMP;   break;
      case '\\': t.id = O_IDIV; break;
      case '^':  t.id = O_POW;  break;
      case '=':  t.id = O_EQ;   break;
      case '<':
        if (n == '>')      { t.id = O_NE; t.len = 2; }
        else if (n == '=') { t.id = O_LE; t.len = 2; }
        else t.id = O_LT;
        break;
      case '>':
        if (n == '=') { t.id = O_GE; t.len = 2; }
        else t.id = O_GT;
        break;
      case '(': t.id = O_LPAR;  break;
      case ')': t.id = O_RPAR;  break;
      case ',': t.id = O_COMMA; break;
      case ';': t.id = O_SEMI;  break;
      case '#': t.id = O_HASH;  break;
      case '[': t.id = O_LBRK;  break;
      case ']': t.id = O_RBRK;  break;
      case '.': t.id = O_DOT;   break;
      case '?':
        t.type = T_KW;
        t.id   = K_PRINT;
        break;
      default:
        setError("Unexpected character '%c'", c);
        m_errorLine = line;
        m_errorCol  = t.col;
        return false;
    }
    p += t.len;
    m_tokens.push_back(t);
  }
  return true;
}


// lexer
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// highlight


void FabBasic::highlight(char const * line, int length, uint8_t * classes)
{
  int i = 0;
  bool afterAs  = false;  // INTEGER, STRING... are types only after AS (STRING is also a function)
  bool afterDot = false;  // the names of the fields may be keywords
  bool fileNum  = false;  // "#" is a file number, not a comment
  while (i < length) {
    char c = line[i];
    if (c == '\'' || (c == '#' && !(fileNum && i + 1 < length && isFileNumber(line[i + 1])))) {
      memset(classes + i, BasicHL_Comment, length - i);
      return;
    }
    if (c != ' ' && c != '\t')
      fileNum = (c == '(' || c == ',' || c == '?');
    if (c == '"') {
      char const * close = scanString(line + i, line + length);
      int j = close ? (int) (close - line) + 1 : length;
      memset(classes + i, BasicHL_String, j - i);
      // {expressions} inside the string
      int bodyEnd = (j - 1 > i && line[j - 1] == '"') ? j - 1 : j;
      for (int k = i + 1; k < bodyEnd; ++k) {
        if (line[k] == '{') {
          if (k + 1 < bodyEnd && line[k + 1] == '{') {
            ++k;
            continue;
          }
          char const * eb = scanBraces(line + k, line + bodyEnd);
          int e = eb ? (int) (eb - line) : bodyEnd;
          classes[k] = BasicHL_Operator;
          highlight(line + k + 1, e - k - 1, classes + k + 1);
          if (e < bodyEnd)
            classes[e] = BasicHL_Operator;
          k = e;
        }
      }
      i = j;
      continue;
    }
    // numbers (not inside names)
    if (isdigit((unsigned char) c) || (c == '.' && i + 1 < length && isdigit((unsigned char) line[i + 1])) ||
        (c == '&' && i + 2 < length && strchr("HhBb", line[i + 1]) && isxdigit((unsigned char) line[i + 2]))) {
      int j = i;
      if (c == '&')
        j += 2;
      while (j < length && (isalnum((unsigned char) line[j]) || line[j] == '.' ||
                            ((line[j] == '-' || line[j] == '+') && j > i && (line[j - 1] == 'e' || line[j - 1] == 'E'))))
        ++j;
      memset(classes + i, BasicHL_Number, j - i);
      i = j;
      continue;
    }
    if (isIdentStart(c)) {
      int j = i;
      while (j < length && isIdentChar(line[j]))
        ++j;
      int len = j - i;
      uint8_t cls = BasicHL_Text;
      if (afterDot) {
        memset(classes + i, cls, len);
        afterDot = false;
        i = j;
        continue;
      }
      if (len == 3 && strncasecmp(line + i, "REM", 3) == 0 && (j == length || !isIdentChar(line[j]))) {
        memset(classes + i, BasicHL_Comment, length - i);
        return;
      }
      bool isType = false;
      if (afterAs)
        for (auto & t : VarTypeNames)
          if ((int) strlen(t.name) == len && strncasecmp(line + i, t.name, len) == 0)
            isType = true;
      afterAs = (len == 2 && strncasecmp(line + i, "AS", 2) == 0);
      int kw = findKeyword(line + i, len);
      fileNum = kw >= 0 && allowsFileNumber(T_KW, kw);
      if (isType || kw >= 0 || isContextWord(line + i, len))
        cls = BasicHL_Keyword;
      else if (len < 16) {
        char name[16];
        for (int k = 0; k < len; ++k)
          name[k] = toupper((unsigned char) line[i + k]);
        name[len] = 0;
        if (findNative(name) >= 0)
          cls = BasicHL_Builtin;
      }
      memset(classes + i, cls, len);
      i = j;
      continue;
    }
    classes[i] = (c == ' ' || c == '\t') ? BasicHL_Text : BasicHL_Operator;
    afterDot = (c == '.');
    ++i;
  }
}


// highlight
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// compiler helpers


void FabBasic::compileError(char const * format, ...)
{
  va_list ap;
  va_start(ap, format);
  vsnprintf(m_errorMsg, sizeof(m_errorMsg), format, ap);
  va_end(ap);
  m_errorLine = tok().line;
  m_errorCol  = tok().col;
  longjmp(m_jmp, 1);
}


FabBasic::Token & FabBasic::tok()
{
  return m_tokens[m_tokPos];
}


void FabBasic::next()
{
  if (m_tokPos < (int) m_tokens.size() - 1)
    ++m_tokPos;
}


FabBasic::Token & FabBasic::peekTok(int offset)
{
  int p = m_tokPos + offset;
  if (p >= (int) m_tokens.size())
    p = (int) m_tokens.size() - 1;
  return m_tokens[p];
}


bool FabBasic::isOp(int op, int offset)
{
  auto & t = peekTok(offset);
  return t.type == T_OP && t.id == op;
}


bool FabBasic::isKw(int kw, int offset)
{
  auto & t = peekTok(offset);
  return t.type == T_KW && t.id == kw;
}


bool FabBasic::acceptOp(int op)
{
  if (isOp(op)) {
    next();
    return true;
  }
  return false;
}


bool FabBasic::acceptKw(int kw)
{
  if (isKw(kw)) {
    next();
    return true;
  }
  return false;
}


static char const * opText(int op)
{
  static char const * const T[] = { "+", "-", "*", "/", "\\", "^", "=", "<>", "<", ">", "<=", ">=", "(", ")", ",", ";", "#", "&", "[", "]", "+=", "-=", "*=", "/=", "&=", "." };
  return T[op];
}


void FabBasic::expectOp(int op, char const * what)
{
  if (!acceptOp(op))
    compileError("Expected '%s'%s%s", opText(op), what ? " " : "", what ? what : "");
}


void FabBasic::expectKw(int kw, char const * what)
{
  if (!acceptKw(kw))
    compileError("Expected %s%s%s", Keywords[kw], what ? " " : "", what ? what : "");
}


bool FabBasic::isStatementEnd()
{
  auto & t = tok();
  return t.type == T_NL || t.type == T_COLON || t.type == T_EOF || (t.type == T_KW && t.id == K_ELSE);
}


void FabBasic::endOfStatement()
{
  auto & t = tok();
  if (t.type == T_NL || t.type == T_COLON)
    next();
  else if (t.type != T_EOF) {
    char n[48];
    tokName(t, n);
    compileError("Unexpected %s", n);
  }
}


void FabBasic::skipNewLines()
{
  while (tok().type == T_NL || tok().type == T_COLON)
    next();
}


// keywords that end a block
bool FabBasic::isBlockEnd()
{
  auto & t = tok();
  if (t.type != T_KW)
    return false;
  switch (t.id) {
    case K_ELSE:
    case K_ELSEIF:
    case K_ENDIF:
    case K_WEND:
    case K_NEXT:
    case K_LOOP:
    case K_UNTIL:
    case K_CASE:
      return true;
    case K_END:
      return isKw(K_IF, 1) || isKw(K_SELECT, 1) || isKw(K_SUB, 1) || isKw(K_FUNCTION, 1) || isKw(K_WHILE, 1) ||
             isTypeWord(1);
    default:
      return false;
  }
}


// pos is the position of a '(' or '[': returns the position of the matching ')' or ']' (or of the line end)
int FabBasic::matchingParen(int pos)
{
  int depth = 0;
  for (int i = pos; i < (int) m_tokens.size(); ++i) {
    auto & t = m_tokens[i];
    if (t.type == T_NL || t.type == T_EOF)
      return i;
    if (t.type == T_OP) {
      if (t.id == O_LPAR || t.id == O_LBRK)
        ++depth;
      else if (t.id == O_RPAR || t.id == O_RBRK) {
        if (--depth == 0)
          return i;
      }
    }
  }
  return (int) m_tokens.size() - 1;
}


// pos is the position of a name: returns the position after its indexes and fields, name(1).field[2]
int FabBasic::pathEnd(int pos)
{
  int last = (int) m_tokens.size() - 1;
  bool paren = true;
  ++pos;
  while (pos < last) {
    auto & t = m_tokens[pos];
    if (t.type != T_OP)
      break;
    if (t.id == O_LBRK || (t.id == O_LPAR && paren)) {
      pos = matchingParen(pos);
      if (m_tokens[pos].type != T_OP)
        break;      // not closed
      ++pos;
      paren = false;
    } else if (t.id == O_DOT && m_tokens[pos + 1].type == T_IDENT) {
      pos += 2;
      paren = true;
    } else
      break;
  }
  return pos < last ? pos : last;
}


// the word TYPE (not reserved: it can also be a name)
bool FabBasic::isTypeWord(int offset)
{
  auto & t = peekTok(offset);
  return t.type == T_IDENT && t.len == 4 && strncasecmp(m_source + t.start, "TYPE", 4) == 0;
}


// description of a token for the error messages
void FabBasic::tokName(Token const & t, char * name)
{
  switch (t.type) {
    case T_EOF:   strcpy(name, "end of program"); break;
    case T_NL:    strcpy(name, "end of line"); break;
    case T_COLON: strcpy(name, "':'"); break;
    case T_KW:    snprintf(name, 48, "%s", Keywords[t.id]); break;
    case T_OP:    snprintf(name, 48, "'%s'", opText(t.id)); break;
    default:
      snprintf(name, 48, "'%.*s'", t.len > 40 ? 40 : t.len, m_source + t.start);
      break;
  }
}


void FabBasic::emit16(uint16_t v)
{
  m_code.push_back(v & 0xff);
  m_code.push_back(v >> 8);
}


void FabBasic::emit32(uint32_t v)
{
  for (int i = 0; i < 4; ++i, v >>= 8)
    m_code.push_back(v & 0xff);
}


int FabBasic::emitJump(uint8_t op)
{
  emit8(op);
  int pos = pc();
  emit32(0);
  return pos;
}


void FabBasic::patch32(int pos, uint32_t value)
{
  for (int i = 0; i < 4; ++i, value >>= 8)
    m_code[pos + i] = value & 0xff;
}


void FabBasic::patchJump(int pos, int target)
{
  patch32(pos, (uint32_t) target);
}


void FabBasic::emitInt(int32_t value)
{
  if (value >= -128 && value <= 127) {
    emit8(OP_PUSHI8);
    emit8((uint8_t) (int8_t) value);
  } else {
    emit8(OP_PUSHI);
    emit32((uint32_t) value);
  }
}


int FabBasic::addString(char const * text, int length)
{
  for (int i = 0; i < (int) m_strings.size(); ++i)
    if (m_strings[i].strLength() == length && memcmp(m_strings[i].str(), text, length) == 0)
      return i;
  if (m_strings.size() >= 65535)
    compileError("Too many strings");
  m_strings.push_back(BasicValue(text, length));
  return (int) m_strings.size() - 1;
}


void FabBasic::emitString(char const * text, int length)
{
  int idx = addString(text, length);
  emit8(OP_PUSHS);
  emit16(idx);
}


// decodes a string token (removes quotes, "" -> ")
// "" -> ", {{ -> {, }} -> }
void FabBasic::decodeString(Token const & t, char * buffer, int size)
{
  bool piece = (t.id == 1);   // piece of an interpolated string: no quotes
  char const * s = m_source + t.start + (piece ? 0 : 1);
  int len = piece ? t.len : t.len - 2, j = 0;
  for (int i = 0; i < len && j < size - 1; ++i) {
    buffer[j++] = s[i];
    if ((s[i] == '"' || s[i] == '{' || s[i] == '}') && i + 1 < len && s[i + 1] == s[i])
      ++i;
  }
  buffer[j] = 0;
}


void FabBasic::markLine()
{
  int line = tok().line;
  if (m_lines.size() >= 2) {
    if ((int) m_lines[m_lines.size() - 1] == line)
      return;
    if (m_lines[m_lines.size() - 2] == (uint32_t) pc()) {
      // same pc: replace the line
      m_lines[m_lines.size() - 1] = line;
      return;
    }
  }
  m_lines.push_back(pc());
  m_lines.push_back(line);
}


void FabBasic::pushLoop(int kind)
{
  Loop l = { kind, 0 };
  m_loops.push_back(l);
}


void FabBasic::popLoop(int continueTarget, int breakTarget)
{
  int idx = (int) m_loops.size() - 1;
  for (int i = 0; i < (int) m_fixups.size(); ) {
    if (m_fixups[i].loop == idx) {
      patchJump(m_fixups[i].pos, m_fixups[i].isContinue ? continueTarget : breakTarget);
      m_fixups.erase(m_fixups.begin() + i);
    } else
      ++i;
  }
  m_loops.pop_back();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// symbols


static void upperName(char * dst, char const * src, int len)
{
  for (int i = 0; i < len; ++i)
    dst[i] = toupper((unsigned char) src[i]);
  dst[len] = 0;
}


// variable of an open "foreach ref" loop, nullptr = not found
FabBasic::Alias * FabBasic::findAlias(char const * name)
{
  for (auto & a : m_aliases)
    if (strcmp(a.name, name) == 0)
      return &a;
  return nullptr;
}


FabBasic::Alias * FabBasic::findAlias(int ref)
{
  for (auto & a : m_aliases)
    if (a.ref == ref)
      return &a;
  return nullptr;
}


// the variable of "foreach ref" can't be declared or used by another loop
void FabBasic::checkNotAlias(char const * name)
{
  if (findAlias(name))
    compileError("%s is the variable of FOREACH REF", name);
}


// "ref" before a name (it is also a valid name for a variable)
bool FabBasic::acceptRef()
{
  if (tok().type != T_IDENT || tok().len != 3 || strncasecmp(m_source + tok().start, "REF", 3) != 0)
    return false;
  auto & t = peekTok(1);
  if (t.type != T_IDENT || (t.len == 2 && strncasecmp(m_source + t.start, "IN", 2) == 0))
    return false;
  next();
  return true;
}


int FabBasic::findLocal(char const * name)
{
  if (m_curFunc < 0 || !name[0])
    return -1;
  if (auto a = findAlias(name))
    return a->ref & 0x7fff;
  for (int i = 0; i < (int) m_locals.size(); ++i)
    if (strcmp(m_locals[i].name, name) == 0)
      return i;
  return -1;
}


int FabBasic::findGlobal(char const * name)
{
  if (!name[0])
    return -1;
  if (m_curFunc < 0)
    if (auto a = findAlias(name))
      return a->ref;
  for (int i = 0; i < (int) m_globalNames.size(); ++i)
    if (strcmp(m_globalNames[i].name, name) == 0)
      return i;
  return -1;
}


int FabBasic::findFunction(char const * name)
{
  for (int i = 0; i < (int) m_funcs.size(); ++i)
    if (strcmp(m_funcs[i].name, name) == 0)
      return i;
  return -1;
}


int FabBasic::findNative(char const * name)
{
  for (int i = (int) m_natives.size() - 1; i >= 0; --i)
    if (strcmp(m_natives[i].name, name) == 0)
      return i;
  return -1;
}


int FabBasic::addLocal(char const * name, bool isConst, int type)
{
  if (m_locals.size() >= 0x7fff)
    compileError("Too many local variables");
  Symbol s = { };
  strcpy(s.name, name);
  s.isConst = isConst;
  s.type    = type;
  m_locals.push_back(s);
  return (int) m_locals.size() - 1;
}


int FabBasic::addGlobal(char const * name, bool isConst)
{
  // pass 2 finds the globals of pass 1 already there
  int i = findGlobal(name);
  if (i >= 0) {
    m_globalNames[i].isConst = isConst;
    return i;
  }
  if (m_globalNames.size() >= 0x7fff)
    compileError("Too many variables");
  Symbol s = { };
  strcpy(s.name, name);
  s.isConst = isConst;
  m_globalNames.push_back(s);
  return (int) m_globalNames.size() - 1;
}


// hidden variable (FOR limits, SELECT value...)
int FabBasic::newTemp()
{
  if (m_curFunc >= 0)
    return addLocal("") | REF_LOCAL;
  Symbol s = { };
  m_globalNames.push_back(s);
  return (int) m_globalNames.size() - 1;
}


// returns the reference of a variable (index | REF_LOCAL for locals), -1 if not found and create is false
int FabBasic::resolveVar(char const * name, bool create, bool * isConst)
{
  int i = findLocal(name);
  if (i >= 0) {
    if (isConst)
      *isConst = m_locals[i].isConst;
    return i | REF_LOCAL;
  }
  i = findGlobal(name);
  if (i >= 0) {
    if (isConst)
      *isConst = m_globalNames[i].isConst;
    return i;
  }
  if (!create)
    return -1;
  if (isConst)
    *isConst = false;
  if (m_curFunc >= 0)
    return addLocal(name) | REF_LOCAL;
  return addGlobal(name);
}


void FabBasic::emitLoadVar(int ref)
{
  if (auto a = findAlias(ref)) {
    emit8(OP_LDELEM);
    emit16(a->array);
    emit16(a->index);
    return;
  }
  emitLoadRaw(ref);
}


void FabBasic::emitLoadRaw(int ref)
{
  emit8(ref & REF_LOCAL ? OP_LOADL : OP_LOADG);
  emit16(ref & 0x7fff);
}


FabBasic::Symbol & FabBasic::symbol(int ref)
{
  return ref & REF_LOCAL ? m_locals[ref & 0x7fff] : m_globalNames[ref];
}


int FabBasic::findType(char const * name)
{
  for (int i = 0; i < (int) m_types.size(); ++i)
    if (strcasecmp(m_types[i].name, name) == 0)
      return i;
  return -1;
}


int FabBasic::findFieldName(char const * name)
{
  for (int i = 0; i < (int) m_fieldNames.size(); ++i)
    if (strcasecmp(m_fieldNames[i].text, name) == 0)
      return i;
  return -1;
}


// name of a declared type for the error messages (32 characters)
void FabBasic::typeName(int type, char * name)
{
  strcpy(name, "ANY");
  if (type >= VT_STRUCT) {
    if (type - VT_STRUCT < (int) m_types.size())
      strcpy(name, m_types[type - VT_STRUCT].name);
  } else
    for (auto & t : VarTypeNames)
      if (t.type == type) {
        strcpy(name, t.name);
        break;
      }
}


// after AS: INTEGER, FLOAT, STRING, ANY... or the name of a structure
int FabBasic::parseTypeName()
{
  if (tok().type != T_IDENT)
    compileError("Expected a type (INTEGER, FLOAT, STRING...)");
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  for (auto & t : VarTypeNames)
    if (strcmp(name, t.name) == 0) {
      next();
      return t.type;
    }
  int s = findType(name);
  if (s < 0)
    compileError("Unknown type %s", name);
  next();
  return VT_STRUCT + s;
}


// sets the declared type of a variable (DIM x AS type)
void FabBasic::declareType(int ref, int type, char const * name)
{
  auto & sym = symbol(ref);
  if (sym.type != VT_ANY && sym.type != type) {
    char tn[32];
    typeName(sym.type, tn);
    compileError("%s is already declared as %s", name, tn);
  }
  sym.type = type;
}


// pushes the initial value of a type
void FabBasic::emitDefault(int type)
{
  if (type >= VT_STRUCT) {
    emit8(OP_MKSTRUCT);
    emit8(type - VT_STRUCT);
  } else if (type == VT_STRING || type == VT_CHAR)
    emitString("", 0);
  else if (type == VT_FLOAT) {
    float z = 0;
    uint32_t bits;
    memcpy(&bits, &z, 4);
    emit8(OP_PUSHF);
    emit32(bits);
  } else
    emitInt(0);
}


void FabBasic::emitStoreVar(int ref)
{
  if (auto a = findAlias(ref)) {
    emitStoreAlias(*a);
    return;
  }
  // variables with a declared type convert the value
  int type = symbol(ref).type;
  if (type != VT_ANY) {
    emit8(OP_CONV);
    emit8(type);
  }
  emitStoreRaw(ref);
}


void FabBasic::emitStoreRaw(int ref)
{
  emit8(ref & REF_LOCAL ? OP_STOREL : OP_STOREG);
  emit16(ref & 0x7fff);
}


// variable of "foreach ref" = value on the stack
void FabBasic::emitStoreAlias(Alias const & alias)
{
  Alias a = alias;
  emit8(OP_STELEM);
  emit16(a.array);
  emit16(a.index);
  int end = pc();
  emit32(0);
  // string: changes the character of the variable after IN, then the one of the copy used by the loop
  LValue & lv = a.source;
  emitStoreRaw(a.ref);
  int last = lv.steps - 1;
  bool field = last >= 0 && lv.step[last].field >= 0;
  if (field)
    emitLValueSteps(lv, lv.steps - 1);
  else
    emitLValuePrefix(lv);
  emitAliasIndex(a);
  emitLoadRaw(a.ref);
  if (field || last > 0) {
    emit8(OP_STFIDX);
    emit16(lv.step[field ? last : last - 1].field);
    emit8(field ? 1 : lv.step[last].count + 1);
  } else
    emitStoreIndexed(lv.ref, last < 0 ? 1 : lv.step[last].count + 1);
  emitAliasIndex(a);
  emitLoadRaw(a.ref);
  emit8(OP_STIDX);
  emit16(a.array);
  emit8(1);
  patchJump(end, pc());
}


// position of the current element
void FabBasic::emitAliasIndex(Alias const & alias)
{
  emitLoadVar(alias.index);
  emitInt(1);
  emit8(OP_SUB);
}


// variable(i1..in) = value, with indexes and value on the stack
void FabBasic::emitStoreIndexed(int ref, int n)
{
  bool alias = findAlias(ref) != nullptr;
  if (alias) {
    // the element (an array or a string) goes through the hidden variable
    emitLoadVar(ref);
    emitStoreRaw(ref);
  }
  emit8(OP_STIDX);
  emit16(ref);
  emit8(n);
  if (alias) {
    emitLoadRaw(ref);
    emitStoreVar(ref);
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// compile


bool FabBasic::compile(char const * source)
{
  clearProgram();
  m_errorMsg[0] = 0;
  m_errorLine = 0;
  m_errorCol  = 0;
  m_usedNativeFlags = 0;
  m_graphicsOff = false;
  m_source = source;
  bool ok = tokenize(source);
  if (ok) {
    // names of every SUB and FUNCTION (so a call before the definition is not taken for an array)
    for (int i = 0; i + 1 < (int) m_tokens.size(); ++i) {
      auto & t = m_tokens[i];
      if (t.type == T_KW && (t.id == K_SUB || t.id == K_FUNCTION) && m_tokens[i + 1].type == T_IDENT &&
          (i == 0 || m_tokens[i - 1].type == T_NL || m_tokens[i - 1].type == T_COLON)) {
        Function fn = { };
        auto & n = m_tokens[i + 1];
        upperName(fn.name, source + n.start, n.len);
        if (findFunction(fn.name) < 0)
          m_funcs.push_back(fn);
      }
      // names of the structures (they can be used before TYPE)
      if (t.type == T_IDENT && t.len == 4 && strncasecmp(source + t.start, "TYPE", 4) == 0 &&
          (i == 0 || m_tokens[i - 1].type == T_NL || m_tokens[i - 1].type == T_COLON) &&
          m_tokens[i + 1].type == T_IDENT && i + 2 < (int) m_tokens.size() &&
          (m_tokens[i + 2].type == T_NL || m_tokens[i + 2].type == T_COLON)) {
        StructType st = { };
        auto & n = m_tokens[i + 1];
        memcpy(st.name, source + n.start, n.len);
        if (findType(st.name) < 0 && (int) m_types.size() < MaxStructTypes)
          m_types.push_back(st);
      }
    }
    ok = compilePass(1);
  }
  if (ok) {
    // pass 2: every global variable and SUB/FUNCTION is known
    for (auto & f : m_funcs)
      f.defined = false;
    for (int i = (int) m_globalNames.size() - 1; i >= 0; --i)
      if (!m_globalNames[i].name[0])
        m_globalNames.erase(m_globalNames.begin() + i);
    ok = compilePass(2);
  }
  m_tokens.clear();
  m_tokens.shrink_to_fit();
  m_locals.clear();
  m_aliases.clear();
  m_refArgs.clear();
  m_source = nullptr;
  if (!ok) {
    clearProgram();
    return false;
  }
  m_code.shrink_to_fit();
  m_programCodeSize = m_code.size();
  m_programLines    = m_lines.size();
  m_programStrings  = m_strings.size();
  m_programData     = m_data.size();
  m_globalsCount = (int) m_globalNames.size();
  m_globals = new (std::nothrow) BasicValue[m_globalsCount > 0 ? m_globalsCount : 1];
  m_stack   = new (std::nothrow) BasicValue[m_stackSize];
  m_frames  = new (std::nothrow) Frame[m_maxFrames];
  if (!m_globals || !m_stack || !m_frames) {
    setError("Out of memory");
    clearProgram();
    return false;
  }
  restart();
  return true;
}


bool FabBasic::execute(char const * statements)
{
  if (!m_globals && !compile(""))
    return false;
  // remove the code of the previous call
  m_code.resize(m_programCodeSize);
  m_lines.resize(m_programLines);
  m_strings.resize(m_programStrings);
  m_data.resize(m_programData);
  m_errorMsg[0] = 0;
  m_errorLine = 0;
  m_errorCol  = 0;
  m_usedNativeFlags = 0;
  m_source = statements;
  bool ok = tokenize(statements);
  uint32_t start = m_code.size();
  if (ok) {
    m_pass      = 2;
    m_immediate = true;
    m_loops.clear();
    m_fixups.clear();
    m_locals.clear();
    m_curFunc = -1;
    m_tokPos  = 0;
    if (setjmp(m_jmp))
      ok = false;
    else {
      parseBlock();
      if (tok().type != T_EOF)
        compileError("Syntax error");
      emit8(OP_HALT);
    }
    m_immediate = false;
  }
  m_tokens.clear();
  m_tokens.shrink_to_fit();
  m_locals.clear();
  m_aliases.clear();
  m_refArgs.clear();
  m_source = nullptr;
  if (ok && (int) m_globalNames.size() > m_globalsCount) {
    // new variables: larger globals array, the existing values are kept
    int count = (int) m_globalNames.size();
    auto g = new (std::nothrow) BasicValue[count];
    if (!g) {
      setError("Out of memory");
      ok = false;
    } else {
      for (int i = 0; i < m_globalsCount; ++i)
        g[i] = std::move(m_globals[i]);
      for (int i = m_globalsCount; i < count; ++i)
        g[i] = defaultValue(m_globalNames[i].type);
      delete [] m_globals;
      m_globals      = g;
      m_globalsCount = count;
    }
  }
  if (!ok) {
    // forget the names added by the failed statements
    m_globalNames.resize(m_globalsCount);
    m_code.resize(m_programCodeSize);
    m_lines.resize(m_programLines);
    m_strings.resize(m_programStrings);
    m_data.resize(m_programData);
    return false;
  }
  for (int i = 0; m_stack && i < m_sp; ++i)
    m_stack[i].clear();
  m_sp          = 0;
  m_fp          = 0;
  m_pc          = start;
  m_channel     = 0;
  m_finished    = false;
  m_stopRequest = false;
  return true;
}


bool FabBasic::compilePass(int pass)
{
  m_pass = pass;
  m_code.clear();
  m_lines.clear();
  m_strings.clear();
  m_data.clear();
  m_loops.clear();
  m_fixups.clear();
  m_locals.clear();
  m_curFunc = -1;
  m_tokPos  = 0;
  if (setjmp(m_jmp))
    return false;
  parseBlock();
  if (tok().type != T_EOF) {
    auto & t = tok();
    if (t.type == T_KW) {
      switch (t.id) {
        case K_ELSE:
        case K_ELSEIF:
        case K_ENDIF:  compileError("%s without IF", Keywords[t.id]);
        case K_WEND:   compileError("WEND without WHILE");
        case K_NEXT:   compileError("NEXT without FOR");
        case K_LOOP:   compileError("LOOP without DO");
        case K_UNTIL:  compileError("UNTIL without REPEAT");
        case K_CASE:   compileError("CASE without SELECT");
        case K_END:
          if (isTypeWord(1))
            compileError("END TYPE without TYPE");
          [[fallthrough]];
        default:       compileError("END %s without %s", Keywords[peekTok().id], Keywords[peekTok().id]);
      }
    }
    compileError("Syntax error");
  }
  emit8(OP_HALT);
  return true;
}


void FabBasic::parseBlock()
{
  while (true) {
    skipNewLines();
    if (tok().type == T_EOF || isBlockEnd())
      return;
    markLine();
    statement();
    endOfStatement();
  }
}


// GRAPHICS OFF: the program doesn't use the graphic screen (a directive: valid for the whole program)
bool FabBasic::stGraphics()
{
  auto & t = tok();
  auto & n = peekTok(1);
  if (!(t.len == 8 && strncasecmp(m_source + t.start, "GRAPHICS", 8) == 0 &&
        n.type == T_IDENT && n.len == 3 && strncasecmp(m_source + n.start, "OFF", 3) == 0))
    return false;
  if (m_immediate)
    compileError("GRAPHICS OFF works only in a program");
  if (m_curFunc >= 0)
    compileError("GRAPHICS OFF can't be inside a SUB or FUNCTION");
  next();
  next();
  m_graphicsOff = true;
  return true;
}


// TYPE name ... END TYPE: defines a structure
bool FabBasic::stType()
{
  if (!isTypeWord())
    return false;
  auto & n = peekTok(1);
  auto & e = peekTok(2);
  bool word = n.type == T_IDENT || (n.type == T_KW && isIdentStart(m_source[n.start]));
  if (!word || !(e.type == T_NL || e.type == T_COLON || e.type == T_EOF))
    return false;
  int startTok = m_tokPos;
  if (m_immediate)
    compileError("TYPE can be defined only in a program");
  if (m_curFunc >= 0)
    compileError("TYPE can't be inside a SUB or FUNCTION");
  next();
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  if (tok().type != T_IDENT)
    compileError("%s is a keyword", name);
  for (auto & t : VarTypeNames)
    if (strcmp(t.name, name) == 0)
      compileError("%s is a type of the language", name);
  int type = findType(name);
  if (type < 0)
    compileError("Too many structures");
  if (m_pass == 1) {
    if (m_types[type].defined)
      compileError("%s is already defined", name);
    m_types[type].defined = true;
  } else if (typeContains(type, type, 0))
    compileError("%s contains itself", name);
  next();
  while (true) {
    skipNewLines();
    if (isKw(K_END) && isTypeWord(1)) {
      next();
      next();
      break;
    }
    if (!isKw(K_DIM)) {
      if (tok().type == T_EOF) {
        m_tokPos = startTok;
        compileError("TYPE without END TYPE");
      }
      compileError("Expected DIM or END TYPE");
    }
    next();
    do {
      // name[sizes] AS type
      StructField f = { };
      if (!(tok().type == T_IDENT || (tok().type == T_KW && isIdentStart(m_source[tok().start]))))
        compileError("Expected the name of a field");
      memcpy(f.name, m_source + tok().start, tok().len);
      if (m_pass == 1)
        for (auto & o : m_types[type].fields)
          if (strcasecmp(o.name, f.name) == 0)
            compileError("Field %s repeated", f.name);
      next();
      if (isOp(O_LPAR) || isOp(O_LBRK)) {
        do {
          int close = isOp(O_LPAR) ? O_RPAR : O_RBRK;
          next();
          do {
            if (f.dims == 4)
              compileError("Too many dimensions (max 4)");
            f.sizes[f.dims++] = parseSize() + 1;
          } while (acceptOp(O_COMMA));
          expectOp(close, nullptr);
        } while (isOp(O_LBRK));
      }
      if (acceptKw(K_AS))
        f.type = parseTypeName();
      if (isOp(O_EQ))
        compileError("A field can't have an initial value");
      if (m_pass == 1) {
        int id = findFieldName(f.name);
        if (id < 0) {
          Name fn;
          strcpy(fn.text, f.name);
          m_fieldNames.push_back(fn);
          id = (int) m_fieldNames.size() - 1;
        }
        f.nameId = id;
        m_types[type].fields.push_back(f);
      }
    } while (acceptOp(O_COMMA));
    if (tok().type != T_NL && tok().type != T_COLON && tok().type != T_EOF)
      endOfStatement();     // error
  }
  if (m_types[type].fields.empty()) {
    m_tokPos = startTok;
    compileError("%s has no fields", name);
  }
  return true;
}


// size of an array field: a number or a constant
int FabBasic::parseSize()
{
  int32_t v = -1;
  if (tok().type == T_INT)
    v = tok().ivalue;
  else if (tok().type == T_IDENT) {
    char name[32];
    upperName(name, m_source + tok().start, tok().len);
    int g = findGlobal(name);
    if (g >= 0 && m_globalNames[g].hasValue)
      v = m_globalNames[g].value;
  }
  auto & after = peekTok(1);
  if (v < 0 || v > 0xffffff || after.type != T_OP || (after.id != O_RPAR && after.id != O_RBRK && after.id != O_COMMA))
    compileError("The size must be a number or a CONST defined as a number");
  next();
  return v;
}


// true when a structure of a type contains (at any level) one of the other type
bool FabBasic::typeContains(int type, int other, int depth)
{
  if (depth > (int) m_types.size())
    return false;
  for (auto & f : m_types[type].fields)
    if (f.type >= VT_STRUCT && (f.type - VT_STRUCT == other || typeContains(f.type - VT_STRUCT, other, depth + 1)))
      return true;
  return false;
}


// records the flags of a used native; with GRAPHICS OFF the natives that need the screen are errors
void FabBasic::useNative(char const * name, uint8_t flags)
{
  if ((flags & BasicUsesGraphics) && m_graphicsOff && !m_immediate && m_pass == 2) {
    m_tokPos -= 1;    // error at the name
    compileError("%s needs the graphic screen (the program has GRAPHICS OFF)", name);
  }
  m_usedNativeFlags |= flags;
}


void FabBasic::statement()
{
  auto & t = tok();
  if (t.type == T_IDENT) {
    if (!stGraphics() && !stType())
      stIdentifier();
    return;
  }
  if (t.type != T_KW) {
    char n[48];
    tokName(t, n);
    compileError("Unexpected %s", n);
  }
  switch (t.id) {
    case K_LET:
      next();
      if (tok().type != T_IDENT)
        compileError("Expected a variable");
      stIdentifier();
      break;
    case K_IF:       stIf();            break;
    case K_FOR:
    case K_FOREACH:  stFor();           break;
    case K_WHILE:    stWhile();         break;
    case K_DO:       stDo();            break;
    case K_REPEAT:   stRepeat();        break;
    case K_SELECT:   stSelect();        break;
    case K_EXIT:     stExit(false);     break;
    case K_CONTINUE: stExit(true);      break;
    case K_SUB:      stSub(false);      break;
    case K_FUNCTION: stSub(true);       break;
    case K_RETURN:   stReturn();        break;
    case K_DIM:
    case K_REDIM:    stDim(false);      break;
    case K_LOCAL:    stDim(true);       break;
    case K_CONST:    stConst();         break;
    case K_PRINT:    stPrint();         break;
    case K_INPUT:    stInput(false);    break;
    case K_OPEN:     stOpen();          break;
    case K_CLOSE:    stClose();         break;
    case K_DATA:     stData();          break;
    case K_READ:     stRead();          break;
    case K_SWAP:     stSwap();          break;
    case K_RESTORE:
      next();
      emit8(OP_RESTORE);
      break;
    case K_LINE:
      if (isKw(K_INPUT, 1)) {
        next();
        stInput(true);
      } else {
        next();
        callStatement("LINE");
      }
      break;
    case K_CALL:
    {
      next();
      if (tok().type != T_IDENT)
        compileError("Expected a SUB name");
      char name[32];
      upperName(name, m_source + tok().start, tok().len);
      next();
      callStatement(name);
      break;
    }
    case K_END:
      next();
      if (!isStatementEnd()) {
        char n[48];
        tokName(tok(), n);
        compileError("Unexpected END %s", n);
      }
      emit8(OP_HALT);
      break;
    default:
      compileError("Unexpected %s", Keywords[t.id]);
  }
}


// statement starting with a name: assignment or call
void FabBasic::stIdentifier()
{
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  auto & after = peekTok(1);
  bool assign = after.type == T_OP && (after.id == O_EQ || after.id == O_PLUSEQ || after.id == O_MINUSEQ ||
                                       after.id == O_MULEQ || after.id == O_DIVEQ || after.id == O_AMPEQ);
  if (assign) {
    // simple variable
    if (findLocal(name) < 0 && findGlobal(name) < 0 && findFunction(name) >= 0)
      compileError("%s is a SUB or FUNCTION: it can't be assigned", name);
    bool isConst;
    int ref = resolveVar(name, true, &isConst);
    if (isConst)
      compileError("%s is a constant", name);
    next();
    int op = tok().id;
    next();
    if (op != O_EQ)
      emitLoadVar(ref);
    expr();
    switch (op) {
      case O_PLUSEQ:  emit8(OP_ADD); break;
      case O_MINUSEQ: emit8(OP_SUB); break;
      case O_MULEQ:   emit8(OP_MUL); break;
      case O_DIVEQ:   emit8(OP_DIV); break;
      case O_AMPEQ:   emit8(OP_CAT); break;
    }
    emitStoreVar(ref);
    return;
  }
  bool callable = findLocal(name) < 0 && findGlobal(name) < 0 && (findFunction(name) >= 0 || findNative(name) >= 0);
  if (after.type == T_OP && (after.id == O_LPAR || after.id == O_LBRK || after.id == O_DOT) && !callable) {
    auto & t = m_tokens[pathEnd(m_tokPos)];
    if (t.type == T_OP &&
        (t.id == O_EQ || t.id == O_PLUSEQ || t.id == O_MINUSEQ || t.id == O_MULEQ || t.id == O_DIVEQ || t.id == O_AMPEQ)) {
      // array element, character or field
      LValue lv;
      parseLValue(lv);
      int op = tok().id;
      next();
      emitLValuePrefix(lv);
      if (op != O_EQ)
        emitLValueLoad(lv);
      expr();
      switch (op) {
        case O_PLUSEQ:  emit8(OP_ADD); break;
        case O_MINUSEQ: emit8(OP_SUB); break;
        case O_MULEQ:   emit8(OP_MUL); break;
        case O_DIVEQ:   emit8(OP_DIV); break;
        case O_AMPEQ:   emit8(OP_CAT); break;
      }
      emitLValueStore(lv);
      return;
    }
  }
  next();
  callStatement(name);
}


// calls a SUB, FUNCTION or native as statement (the name has been taken)
void FabBasic::callStatement(char const * name)
{
  int f = findFunction(name);
  if (f >= 0) {
    int firstRef = (int) m_refArgs.size();
    int argc = parseArgs(true, f);
    if (m_pass == 2 && argc != m_funcs[f].params)
      compileError("%s needs %d argument%s", name, m_funcs[f].params, m_funcs[f].params == 1 ? "" : "s");
    emitCall(f, argc, firstRef);
    emit8(OP_POP);
    return;
  }
  int n = findNative(name);
  if (n >= 0) {
    auto & nat = m_natives[n];
    if (!(nat.flags & BasicStatement))
      compileError("%s is a function: use it in an expression", name);
    useNative(name, nat.flags);
    int argc = parseArgs(true);
    if (argc < nat.minArgs || (nat.maxArgs >= 0 && argc > nat.maxArgs))
      compileError("Wrong number of arguments for %s", name);
    emit8(OP_NATIVE);
    emit16(n);
    emit8(argc);
    emit8(OP_POP);
    return;
  }
  if (m_pass == 1) {
    // may be a SUB defined later
    int argc = parseArgs(true);
    emit8(OP_CALL);
    emit16(0);
    emit8(argc);
    emit8(OP_POP);
    return;
  }
  m_tokPos -= 1;
  compileError("Unknown command %s", name);
}


// argument of a call: the ones of the ref parameters must be variables, remembered in m_refArgs
void FabBasic::argument(int func, int index)
{
  if (func < 0 || index >= 32 || !(m_funcs[func].refParams >> index & 1)) {
    expr();
    return;
  }
  LValue lv;
  parseRefSource(lv, "The argument of a REF parameter");
  if (!isOp(O_COMMA) && !isOp(O_RPAR) && !isStatementEnd())
    compileError("The argument of a REF parameter must be a variable");
  freezeLValue(lv);
  emitLValueLoad(lv);
  m_refArgs.push_back(lv);
}


// call of a SUB or FUNCTION, then the new values of the ref parameters go back to the variables
void FabBasic::emitCall(int func, int argc, int firstRef)
{
  emit8(OP_CALL);
  emit16(func);
  emit8(argc);
  // the values are on the stack, over the result
  while ((int) m_refArgs.size() > firstRef) {
    LValue lv = m_refArgs.back();
    m_refArgs.pop_back();
    if (lv.steps == 0)
      emitStoreVar(lv.ref);
    else {
      int value = newTemp();
      emitStoreVar(value);
      emitLValuePrefix(lv);
      emitLoadVar(value);
      emitLValueStore(lv);
      // the hidden variable must not keep the value: a structure in use is copied by the assignments
      emitInt(0);
      emitStoreVar(value);
    }
  }
}


// variable after "foreach ref ... in" or argument of a ref parameter
void FabBasic::parseRefSource(LValue & lv, char const * what)
{
  if (tok().type != T_IDENT)
    compileError("%s must be a variable", what);
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  if (findLocal(name) < 0 && findGlobal(name) < 0 && (findFunction(name) >= 0 || findNative(name) >= 0))
    compileError("%s must be a variable", what);
  parseLValue(lv);
}


// evaluates the indexes once, into hidden variables: the path always means the same element
void FabBasic::freezeLValue(LValue & lv)
{
  int save = m_tokPos;
  for (int i = 0; i < lv.steps; ++i) {
    auto & step = lv.step[i];
    if (step.field >= 0)
      continue;
    m_tokPos = step.tok;
    step.count = parseIndexes();
    for (int k = 0; k < step.count; ++k) {
      int temp = newTemp();
      if (k == 0)
        step.temp = temp;
    }
    for (int k = step.count - 1; k >= 0; --k)
      emitStoreVar(step.temp + k);
  }
  m_tokPos = save;
}


// pushes the indexes of a step
int FabBasic::emitIndexes(LValue & lv, int index)
{
  auto & step = lv.step[index];
  if (step.temp >= 0) {
    for (int k = 0; k < step.count; ++k)
      emitLoadVar(step.temp + k);
    return step.count;
  }
  int save = m_tokPos;
  m_tokPos = step.tok;
  int n = parseIndexes();
  m_tokPos = save;
  return n;
}


// arguments of a statement call: "a, b" or "(a, b)"
int FabBasic::parseArgs(bool statement, int func)
{
  if (isStatementEnd())
    return 0;
  if (isOp(O_LPAR)) {
    int close = matchingParen(m_tokPos);
    auto & t = m_tokens[close + 1 < (int) m_tokens.size() ? close + 1 : close];
    bool endAfter = t.type == T_NL || t.type == T_COLON || t.type == T_EOF || (t.type == T_KW && t.id == K_ELSE);
    if (m_tokens[close].type == T_OP && endAfter) {
      next();
      int n = 0;
      if (!isOp(O_RPAR)) {
        do {
          argument(func, n);
          ++n;
        } while (acceptOp(O_COMMA));
      }
      expectOp(O_RPAR, nullptr);
      return n;
    }
  }
  int n = 0;
  do {
    argument(func, n);
    ++n;
  } while (acceptOp(O_COMMA));
  (void) statement;
  return n;
}


// variable, array element, character of a string or field: takes the tokens, generates no code
void FabBasic::parseLValue(LValue & lv)
{
  if (tok().type != T_IDENT)
    compileError("Expected a variable");
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  next();
  bool isConst = false;
  lv.steps   = 0;
  lv.indexes = 0;
  if (isOp(O_LPAR) || isOp(O_LBRK) || isOp(O_DOT)) {
    lv.ref = resolveVar(name, m_pass == 1, &isConst);
    if (lv.ref < 0) {
      m_tokPos -= 1;
      compileError("%s not declared (use DIM)", name);
    }
  } else {
    if (findLocal(name) < 0 && findGlobal(name) < 0 && findFunction(name) >= 0) {
      m_tokPos -= 1;
      compileError("%s is a SUB or FUNCTION", name);
    }
    lv.ref = resolveVar(name, true, &isConst);
  }
  if (isConst) {
    m_tokPos -= 1;
    compileError("%s is a constant", name);
  }
  lv.path = { symbol(lv.ref).type, 0 };
  bool paren = true;
  while (isOp(O_LBRK) || isOp(O_DOT) || (paren && isOp(O_LPAR))) {
    if (lv.steps == LValue::MaxSteps)
      compileError("Expression too complex");
    auto & step = lv.step[lv.steps++];
    step.temp  = -1;
    step.count = 0;
    if (acceptOp(O_DOT)) {
      step.tok   = -1;
      step.field = parseFieldName(lv.path);
      paren = true;
    } else {
      step.tok   = m_tokPos;
      step.field = -1;
      int n = 0;
      do {
        int close = matchingParen(m_tokPos);
        if (m_tokens[close].type != T_OP)
          compileError("Expected '%s'", isOp(O_LPAR) ? ")" : "]");
        // only the dimensions are needed here: count the commas at this level
        int depth = 0;
        ++n;
        for (int i = m_tokPos; i < close; ++i) {
          auto & t = m_tokens[i];
          if (t.type == T_OP) {
            if (t.id == O_LPAR || t.id == O_LBRK)
              ++depth;
            else if (t.id == O_RPAR || t.id == O_RBRK)
              --depth;
            else if (t.id == O_COMMA && depth == 1)
              ++n;
          }
        }
        m_tokPos = close + 1;
      } while (isOp(O_LBRK));
      indexedPath(lv.path, n);
      paren = false;
    }
  }
}


// pushes the value of the variable followed by the first count steps
void FabBasic::emitLValueSteps(LValue & lv, int count)
{
  emitLoadVar(lv.ref);
  for (int i = 0; i < count; ++i) {
    if (lv.step[i].field >= 0) {
      emit8(OP_FIELD);
      emit16(lv.step[i].field);
    } else {
      int n = emitIndexes(lv, i);
      emit8(OP_INDEX);
      emit8(n);
    }
  }
}


// pushes what emitLValueStore() needs under the value: the structure that contains the field and the indexes
void FabBasic::emitLValuePrefix(LValue & lv)
{
  if (lv.steps == 0)
    return;
  int last = lv.steps - 1;
  if (lv.step[last].field >= 0) {
    emitLValueSteps(lv, last);
    return;
  }
  if (last > 0)
    emitLValueSteps(lv, last - 1);
  lv.indexes = emitIndexes(lv, last);
}


void FabBasic::emitLValueLoad(LValue & lv)
{
  emitLValueSteps(lv, lv.steps);
}


void FabBasic::emitLValueStore(LValue & lv)
{
  if (lv.steps == 0) {
    emitStoreVar(lv.ref);
    return;
  }
  int last = lv.steps - 1;
  if (lv.step[last].field >= 0) {
    emit8(OP_STFIELD);
    emit16(lv.step[last].field);
  } else if (last > 0) {
    emit8(OP_STFIDX);
    emit16(lv.step[last - 1].field);
    emit8(lv.indexes);
  } else
    emitStoreIndexed(lv.ref, lv.indexes);
}


// index expressions from '(' or '[' up to the closing bracket (included): (1, 2)  [1, 2]  [1][2]
int FabBasic::parseIndexes()
{
  int n = 0;
  do {
    int close = isOp(O_LPAR) ? O_RPAR : O_RBRK;
    next();
    do {
      expr();
      ++n;
    } while (acceptOp(O_COMMA));
    expectOp(close, nullptr);
  } while (isOp(O_LBRK));
  if (n > 8)
    compileError("Too many indexes");
  return n;
}


// path: type of what precedes the '.', then of the field. Returns the id of the name
int FabBasic::parseFieldName(PathType & path)
{
  if (tok().type != T_IDENT)
    compileError("Expected the name of a field after '.'");
  char name[32];
  int len = tok().len;
  memcpy(name, m_source + tok().start, len);
  name[len] = 0;
  int id = findFieldName(name);
  if (m_pass == 2) {
    if (id < 0)
      compileError("No structure has a field %s", name);
    if (path.dims > 0)
      compileError("An array has no fields: the index is missing");
    if (path.type != VT_ANY && path.type < VT_STRUCT)
      compileError("Not a structure: it has no field %s", name);
  }
  PathType result = { VT_ANY, 0 };
  if (path.type >= VT_STRUCT && path.dims == 0 && m_types[path.type - VT_STRUCT].defined) {
    bool found = false;
    for (auto & f : m_types[path.type - VT_STRUCT].fields)
      if (f.nameId == id) {
        result = { f.type, f.dims };
        found = true;
      }
    if (!found && m_pass == 2)
      compileError("%s has no field %s", m_types[path.type - VT_STRUCT].name, name);
  }
  path = result;
  next();
  return id < 0 ? 0 : id;
}


// type of a path after n indexes
void FabBasic::indexedPath(PathType & path, int n)
{
  if (path.dims > 0 && n == path.dims)
    path.dims = 0;                // element of an array field
  else
    path = { VT_ANY, 0 };         // array variable or character: not known here
}


// [indexes] and .field after a value (paren: also (indexes), after a variable)
void FabBasic::postfix(PathType path, bool paren)
{
  while (true) {
    if (isOp(O_LBRK) || (paren && isOp(O_LPAR))) {
      int n = parseIndexes();
      emit8(OP_INDEX);
      emit8(n);
      indexedPath(path, n);
      paren = false;
    } else if (acceptOp(O_DOT)) {
      int id = parseFieldName(path);
      emit8(OP_FIELD);
      emit16(id);
      paren = true;
    } else
      break;
  }
}


void FabBasic::stIf()
{
  int startTok = m_tokPos;
  next();
  expr();
  expectKw(K_THEN, nullptr);
  if (tok().type == T_NL || tok().type == T_EOF) {
    // block IF
    int ends[64], endsCount = 0;
    int jz = emitJump(OP_JZ);
    parseBlock();
    while (true) {
      if (isKw(K_ELSEIF) || (isKw(K_ELSE) && isKw(K_IF, 1))) {
        if (jz < 0)
          compileError("ELSEIF after ELSE");
        if (endsCount == 64)
          compileError("Too many ELSEIF");
        ends[endsCount++] = emitJump(OP_JMP);
        patchJump(jz, pc());
        if (isKw(K_ELSE))
          next();
        next();
        markLine();
        expr();
        expectKw(K_THEN, nullptr);
        jz = emitJump(OP_JZ);
        parseBlock();
      } else if (isKw(K_ELSE)) {
        if (jz < 0)
          compileError("ELSE after ELSE");
        if (endsCount == 64)
          compileError("Too many ELSEIF");
        ends[endsCount++] = emitJump(OP_JMP);
        patchJump(jz, pc());
        jz = -1;
        next();
        parseBlock();
      } else if (isKw(K_ENDIF)) {
        next();
        break;
      } else if (isKw(K_END) && isKw(K_IF, 1)) {
        next();
        next();
        break;
      } else {
        m_tokPos = startTok;
        compileError("IF without END IF");
      }
    }
    if (jz >= 0)
      patchJump(jz, pc());
    for (int i = 0; i < endsCount; ++i)
      patchJump(ends[i], pc());
  } else {
    // single line IF
    int jz = emitJump(OP_JZ);
    while (true) {
      statement();
      if (tok().type == T_COLON) {
        next();
        if (tok().type == T_NL || tok().type == T_EOF || isKw(K_ELSE))
          break;
        continue;
      }
      break;
    }
    if (isKw(K_ELSE)) {
      int je = emitJump(OP_JMP);
      patchJump(jz, pc());
      next();
      while (true) {
        statement();
        if (tok().type == T_COLON) {
          next();
          if (tok().type == T_NL || tok().type == T_EOF)
            break;
          continue;
        }
        break;
      }
      patchJump(je, pc());
    } else
      patchJump(jz, pc());
  }
}


// FOR variable: inside SUB and FUNCTION always local
int FabBasic::forVariable(char const * name)
{
  bool isConst = false;
  int var;
  checkNotAlias(name);
  if (m_curFunc >= 0) {
    int l = findLocal(name);
    if (l >= 0)
      isConst = m_locals[l].isConst;
    var = (l >= 0 ? l : addLocal(name)) | REF_LOCAL;
  } else
    var = resolveVar(name, true, &isConst);
  if (isConst)
    compileError("%s is a constant", name);
  return var;
}


void FabBasic::stFor()
{
  int startTok = m_tokPos;
  bool forEach = isKw(K_FOREACH);
  next();
  if (!forEach && tok().type == T_IDENT && tok().len == 4 && strncasecmp(m_source + tok().start, "EACH", 4) == 0) {
    forEach = true;
    next();
  }
  if (forEach) {
    // FOREACH [REF] var [, index] IN expr   (or FOR EACH)
    bool isRef = acceptRef();
    if (tok().type != T_IDENT)
      compileError("Expected a variable");
    char name[32];
    upperName(name, m_source + tok().start, tok().len);
    Alias alias = { };
    strcpy(alias.name, name);
    if (isRef && findFunction(name) >= 0)
      compileError("%s is a SUB or FUNCTION", name);
    if (isRef)
      checkNotAlias(name);
    int var = isRef ? (int) NO_VAR : forVariable(name);
    next();
    int indexVar = -1;
    if (acceptOp(O_COMMA)) {
      if (tok().type != T_IDENT)
        compileError("Expected the index variable");
      upperName(name, m_source + tok().start, tok().len);
      if (isRef && strcmp(name, alias.name) == 0)
        compileError("The index needs another name");
      indexVar = forVariable(name);
      next();
    }
    if (!(tok().type == T_IDENT && tok().len == 2 && strncasecmp(m_source + tok().start, "IN", 2) == 0))
      compileError("Expected IN");
    next();
    int arr = newTemp(), idx = newTemp();
    if (isRef) {
      parseRefSource(alias.source, "What follows IN in FOREACH REF");
      if (!isStatementEnd())
        compileError("What follows IN in FOREACH REF must be a variable");
      freezeLValue(alias.source);
      emitLValueLoad(alias.source);
      alias.ref   = newTemp();
      alias.array = arr;
      alias.index = idx;
    } else
      expr();
    emitStoreVar(arr);
    emitInt(0);
    emitStoreVar(idx);
    int top = pc();
    emit8(OP_EACH);
    emit16(arr);
    emit16(idx);
    emit16(var);
    int endPos = pc();
    emit32(0);
    if (indexVar >= 0) {
      // index of the current element: OP_EACH already advanced idx
      emitLoadVar(idx);
      emitInt(1);
      emit8(OP_SUB);
      emitStoreVar(indexVar);
    }
    if (isRef)
      m_aliases.push_back(alias);
    pushLoop(LOOP_FOR);
    parseBlock();
    if (!acceptKw(K_NEXT)) {
      m_tokPos = startTok;
      compileError("FOR without NEXT");
    }
    if (tok().type == T_IDENT)
      next();
    if (isRef)
      m_aliases.pop_back();
    emit8(OP_JMP);
    emit32(top);
    patchJump(endPos, pc());
    popLoop(top, pc());
    return;
  }
  if (tok().type != T_IDENT)
    compileError("Expected a variable");
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  int var = forVariable(name);
  next();
  expectOp(O_EQ, nullptr);
  expr();
  emitStoreVar(var);
  expectKw(K_TO, nullptr);
  int lim = newTemp(), step = newTemp();
  expr();
  emitStoreVar(lim);
  if (acceptKw(K_STEP))
    expr();
  else
    emitInt(1);
  emitStoreVar(step);
  emit8(OP_FORTEST);
  emit16(var);
  emit16(lim);
  emit16(step);
  int endPos = pc();
  emit32(0);
  int body = pc();
  pushLoop(LOOP_FOR);
  parseBlock();
  if (!acceptKw(K_NEXT)) {
    m_tokPos = startTok;
    compileError("FOR without NEXT");
  }
  if (tok().type == T_IDENT)
    next();
  int cont = pc();
  emit8(OP_FORNEXT);
  emit16(var);
  emit16(lim);
  emit16(step);
  emit32(body);
  patchJump(endPos, pc());
  popLoop(cont, pc());
}


void FabBasic::stWhile()
{
  int startTok = m_tokPos;
  next();
  int top = pc();
  expr();
  int jz = emitJump(OP_JZ);
  pushLoop(LOOP_WHILE);
  parseBlock();
  if (acceptKw(K_WEND))
    ;
  else if (isKw(K_END) && isKw(K_WHILE, 1)) {
    next();
    next();
  } else {
    m_tokPos = startTok;
    compileError("WHILE without WEND");
  }
  emit8(OP_JMP);
  emit32(top);
  patchJump(jz, pc());
  popLoop(top, pc());
}


void FabBasic::stDo()
{
  int startTok = m_tokPos;
  next();
  int top = pc();
  int exitJump = -1;
  if (isKw(K_WHILE) || isKw(K_UNTIL)) {
    bool isWhile = isKw(K_WHILE);
    next();
    expr();
    exitJump = emitJump(isWhile ? OP_JZ : OP_JNZ);
  }
  pushLoop(LOOP_DO);
  parseBlock();
  if (!acceptKw(K_LOOP)) {
    m_tokPos = startTok;
    compileError("DO without LOOP");
  }
  int cont = pc();
  if (acceptKw(K_WHILE)) {
    expr();
    emit8(OP_JNZ);
    emit32(top);
  } else if (acceptKw(K_UNTIL)) {
    expr();
    emit8(OP_JZ);
    emit32(top);
  } else {
    emit8(OP_JMP);
    emit32(top);
  }
  if (exitJump >= 0)
    patchJump(exitJump, pc());
  popLoop(cont, pc());
}


void FabBasic::stRepeat()
{
  int startTok = m_tokPos;
  next();
  int top = pc();
  pushLoop(LOOP_REPEAT);
  parseBlock();
  if (!acceptKw(K_UNTIL)) {
    m_tokPos = startTok;
    compileError("REPEAT without UNTIL");
  }
  int cont = pc();
  expr();
  emit8(OP_JZ);
  emit32(top);
  popLoop(cont, pc());
}


void FabBasic::stSelect()
{
  int startTok = m_tokPos;
  next();
  expectKw(K_CASE, nullptr);
  int value = newTemp();
  expr();
  emitStoreVar(value);
  endOfStatement();
  skipNewLines();
  int ends[128], endsCount = 0;
  bool hasElse = false;
  while (true) {
    skipNewLines();
    if (isKw(K_END) && isKw(K_SELECT, 1)) {
      next();
      next();
      break;
    }
    if (!isKw(K_CASE)) {
      if (tok().type == T_EOF)
        m_tokPos = startTok;
      compileError(tok().type == T_EOF ? "SELECT without END SELECT" : "Expected CASE or END SELECT");
    }
    if (hasElse)
      compileError("CASE after CASE ELSE");
    markLine();
    next();
    if (acceptKw(K_ELSE)) {
      hasElse = true;
      parseBlock();
      continue;
    }
    // conditions
    bool first = true;
    do {
      if (acceptKw(K_IS)) {
        if (tok().type != T_OP || tok().id < O_EQ || tok().id > O_GE)
          compileError("Expected a comparison operator after IS");
        int op = tok().id;
        next();
        emitLoadVar(value);
        exprConcat();
        static const uint8_t Ops[] = { OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE };
        emit8(Ops[op - O_EQ]);
      } else {
        emitLoadVar(value);
        expr();
        if (acceptKw(K_TO)) {
          emit8(OP_GE);
          emitLoadVar(value);
          expr();
          emit8(OP_LE);
          emit8(OP_AND);
        } else
          emit8(OP_EQ);
      }
      if (!first)
        emit8(OP_OR);
      first = false;
    } while (acceptOp(O_COMMA));
    int jz = emitJump(OP_JZ);
    parseBlock();
    if (endsCount == 128)
      compileError("Too many CASE");
    ends[endsCount++] = emitJump(OP_JMP);
    patchJump(jz, pc());
  }
  for (int i = 0; i < endsCount; ++i)
    patchJump(ends[i], pc());
}


void FabBasic::stExit(bool isContinue)
{
  next();
  int kind = -1;
  if (isKw(K_SUB) || isKw(K_FUNCTION)) {
    if (isContinue)
      compileError("CONTINUE %s is not allowed", Keywords[tok().id]);
    if (m_curFunc < 0)
      compileError("EXIT %s outside a %s", Keywords[tok().id], Keywords[tok().id]);
    next();
    // return the default value
    emitDefault(m_funcs[m_curFunc].isFunction ? (int) m_funcs[m_curFunc].retType : (int) VT_ANY);
    emit8(OP_RET);
    return;
  }
  if (acceptKw(K_FOR) || acceptKw(K_FOREACH))
    kind = LOOP_FOR;
  else if (acceptKw(K_WHILE))
    kind = LOOP_WHILE;
  else if (acceptKw(K_DO))
    kind = LOOP_DO;
  else if (acceptKw(K_REPEAT))
    kind = LOOP_REPEAT;
  int loop = (int) m_loops.size() - 1;
  if (kind >= 0)
    while (loop >= 0 && m_loops[loop].kind != kind)
      --loop;
  if (loop < 0) {
    static char const * const K[] = { "FOR", "WHILE", "DO", "REPEAT" };
    if (kind >= 0)
      compileError("%s %s outside a %s loop", isContinue ? "CONTINUE" : "EXIT", K[kind], K[kind]);
    compileError("%s outside a loop", isContinue ? "CONTINUE" : "EXIT");
  }
  int pos = emitJump(OP_JMP);
  Fixup f = { loop, pos, isContinue };
  m_fixups.push_back(f);
}


void FabBasic::stSub(bool isFunction)
{
  int startTok = m_tokPos;
  if (m_immediate)
    compileError("SUB and FUNCTION can't be defined in immediate mode");
  if (m_curFunc >= 0)
    compileError("SUB and FUNCTION can't be nested");
  if (!m_loops.empty())
    compileError("SUB and FUNCTION can't be inside a loop");
  next();
  if (tok().type != T_IDENT)
    compileError("Expected a name");
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  int f = findFunction(name);
  if (f >= 0 && m_funcs[f].defined)
    compileError("%s is already defined", name);
  if (f < 0) {
    if (m_funcs.size() >= 0xffff)
      compileError("Too many SUB and FUNCTION");
    Function fn = { };
    strcpy(fn.name, name);
    m_funcs.push_back(fn);
    f = (int) m_funcs.size() - 1;
  }
  next();
  int jmp = emitJump(OP_JMP);
  m_funcs[f].entry      = pc();
  m_funcs[f].isFunction = isFunction;
  m_funcs[f].defined    = true;
  m_curFunc = f;
  m_locals.clear();
  int params = 0;
  uint32_t refParams = 0;
  if (acceptOp(O_LPAR)) {
    if (!isOp(O_RPAR)) {
      do {
        // [REF] name [AS type]
        if (acceptRef()) {
          if (params >= 32)
            compileError("REF is allowed only for the first 32 parameters");
          refParams |= 1u << params;
        }
        if (tok().type != T_IDENT)
          compileError("Expected a parameter name");
        char pname[32];
        upperName(pname, m_source + tok().start, tok().len);
        if (findLocal(pname) >= 0)
          compileError("Parameter %s repeated", pname);
        next();
        // optional "AS type"
        int ptype = VT_ANY;
        if (acceptKw(K_AS))
          ptype = parseTypeName();
        addLocal(pname, false, ptype);
        ++params;
      } while (acceptOp(O_COMMA));
    }
    expectOp(O_RPAR, nullptr);
  }
  if (params > 255)
    compileError("Too many parameters");
  m_funcs[f].params    = params;
  m_funcs[f].refParams = refParams;
  m_funcs[f].retType = VT_ANY;
  if (acceptKw(K_AS)) {
    if (!isFunction)
      compileError("A SUB has no result type");
    m_funcs[f].retType = parseTypeName();
  }
  endOfStatement();
  parseBlock();
  if (!(isKw(K_END) && isKw(isFunction ? K_FUNCTION : K_SUB, 1))) {
    if (tok().type == T_EOF || isKw(K_SUB) || isKw(K_FUNCTION))
      m_tokPos = startTok;
    compileError("%s without END %s", Keywords[isFunction ? K_FUNCTION : K_SUB], Keywords[isFunction ? K_FUNCTION : K_SUB]);
  }
  markLine();
  next();
  next();
  emitDefault(isFunction ? (int) m_funcs[f].retType : (int) VT_ANY);
  emit8(OP_RET);
  m_funcs[f].localTypes.clear();
  for (auto & l : m_locals)
    m_funcs[f].localTypes.push_back(l.type);
  m_curFunc = -1;
  m_locals.clear();
  patchJump(jmp, pc());
}


void FabBasic::stReturn()
{
  next();
  if (m_curFunc < 0)
    compileError("RETURN outside a SUB or FUNCTION");
  int type = m_funcs[m_curFunc].isFunction ? (int) m_funcs[m_curFunc].retType : (int) VT_ANY;
  if (isStatementEnd())
    emitDefault(type);
  else {
    if (!m_funcs[m_curFunc].isFunction)
      compileError("A SUB can't return a value");
    expr();
    if (type != VT_ANY) {
      emit8(OP_CONV);
      emit8(type);
    }
  }
  emit8(OP_RET);
}


void FabBasic::stDim(bool local)
{
  if (local && m_curFunc < 0)
    compileError("LOCAL outside a SUB or FUNCTION");
  next();
  do {
    if (tok().type != T_IDENT)
      compileError("Expected a variable name");
    char name[32];
    upperName(name, m_source + tok().start, tok().len);
    if (findFunction(name) >= 0)
      compileError("%s is a SUB or FUNCTION", name);
    checkNotAlias(name);
    int ref;
    if (m_curFunc >= 0) {
      int l = findLocal(name);
      ref = (l >= 0 ? l : addLocal(name)) | REF_LOCAL;
    } else
      ref = addGlobal(name);
    next();
    if (isOp(O_LPAR) || isOp(O_LBRK)) {
      // array: DIM name(sizes) [AS type], the type is the one of the elements. Also name[sizes], name[size][size]
      int n = parseIndexes();
      if (n > 4)
        compileError("Too many dimensions (max 4)");
      int type = VT_ANY;
      if (acceptKw(K_AS))
        type = parseTypeName();
      if (symbol(ref).type != VT_ANY) {
        char tn[32];
        typeName(symbol(ref).type, tn);
        compileError("%s is declared as %s, not as an array", name, tn);
      }
      emit8(OP_MKDIM);
      emit8(n);
      emit8(type);
      emitStoreVar(ref);
    } else {
      // DIM name [AS type] [= value]
      int type = VT_ANY;
      if (acceptKw(K_AS)) {
        type = parseTypeName();
        declareType(ref, type, name);
      }
      if (acceptOp(O_EQ))
        expr();
      else
        emitDefault(type);
      emitStoreVar(ref);
    }
  } while (acceptOp(O_COMMA));
}


void FabBasic::stConst()
{
  next();
  do {
    if (tok().type != T_IDENT)
      compileError("Expected a constant name");
    char name[32];
    upperName(name, m_source + tok().start, tok().len);
    checkNotAlias(name);
    next();
    expectOp(O_EQ, nullptr);
    Token value = tok();
    auto & after = peekTok(1);
    bool isNumber = value.type == T_INT && (after.type == T_NL || after.type == T_COLON || after.type == T_EOF ||
                                            (after.type == T_OP && after.id == O_COMMA));
    expr();
    int ref;
    if (m_curFunc >= 0) {
      if (findLocal(name) >= 0 && m_pass == 2)
        compileError("%s already declared", name);
      ref = addLocal(name, true) | REF_LOCAL;
    } else
      ref = addGlobal(name, true);
    symbol(ref).hasValue = isNumber;
    symbol(ref).value    = value.ivalue;
    emitStoreVar(ref);
  } while (acceptOp(O_COMMA));
}


void FabBasic::stPrint()
{
  next();
  bool channel = false;
  if (acceptOp(O_HASH)) {
    expr();
    emit8(OP_SETCHAN);
    channel = true;
    if (!acceptOp(O_COMMA) && !isStatementEnd())
      compileError("Expected ','");
  }
  bool newLine = true;
  while (!isStatementEnd()) {
    if (acceptOp(O_SEMI)) {
      newLine = false;
      continue;
    }
    if (acceptOp(O_COMMA)) {
      emit8(OP_PRINTTAB);
      newLine = false;
      continue;
    }
    expr();
    emit8(OP_PRINT);
    newLine = true;
  }
  if (newLine)
    emit8(OP_PRINTNL);
  if (channel) {
    emitInt(0);
    emit8(OP_SETCHAN);
  }
}


void FabBasic::stInput(bool lineInput)
{
  next();
  bool channel = false;
  if (acceptOp(O_HASH)) {
    expr();
    emit8(OP_SETCHAN);
    expectOp(O_COMMA, nullptr);
    channel = true;
  }
  // prompt: a string, also interpolated (its tokens are between parentheses)
  int afterPrompt = 0;
  if (tok().type == T_STR)
    afterPrompt = 1;
  else if (tok().type == T_OP && tok().id == O_LPAR && tok().ivalue == 1)
    afterPrompt = matchingParen(m_tokPos) - m_tokPos + 1;
  if (afterPrompt && (isOp(O_SEMI, afterPrompt) || isOp(O_COMMA, afterPrompt))) {
    expr();
    emit8(OP_PRINT);
    if (tok().id == O_SEMI && !lineInput) {
      emitString("? ", 2);
      emit8(OP_PRINT);
    }
    next();
  } else if (!channel && !lineInput) {
    emitString("? ", 2);
    emit8(OP_PRINT);
  }
  if (!channel)
    m_usedNativeFlags |= BasicUsesScreen;   // reads the keyboard
  LValue lvs[16];
  int count = 0;
  do {
    if (count == 16)
      compileError("Too many variables");
    parseLValue(lvs[count++]);
  } while (!lineInput && acceptOp(O_COMMA));
  int line = newTemp();
  emit8(OP_INPUT);
  emitStoreVar(line);
  for (int i = 0; i < count; ++i) {
    emitLValuePrefix(lvs[i]);
    emitLoadVar(line);
    if (!lineInput) {
      // field i: string for variables and fields declared AS STRING or CHAR, otherwise number when it looks like a number
      bool isStr = lvs[i].path.dims == 0 && (lvs[i].path.type == VT_STRING || lvs[i].path.type == VT_CHAR);
      emit8(OP_INFIELD);
      emit8(count == 1 ? 255 : i);
      emit8(isStr);
    }
    emitLValueStore(lvs[i]);
  }
  if (channel) {
    emitInt(0);
    emit8(OP_SETCHAN);
  }
}


void FabBasic::stOpen()
{
  next();
  expr();
  expectKw(K_FOR, nullptr);
  int mode = -1;
  if (acceptKw(K_INPUT))
    mode = 0;
  else if (tok().type == T_IDENT && tok().len == 6 && strncasecmp(m_source + tok().start, "OUTPUT", 6) == 0) {
    mode = 1;
    next();
  } else if (tok().type == T_IDENT && tok().len == 6 && strncasecmp(m_source + tok().start, "APPEND", 6) == 0) {
    mode = 2;
    next();
  } else
    compileError("Expected INPUT, OUTPUT or APPEND");
  emitInt(mode);
  expectKw(K_AS, nullptr);
  acceptOp(O_HASH);
  expr();
  emit8(OP_OPEN);
}


void FabBasic::stClose()
{
  next();
  if (isStatementEnd()) {
    emitInt(-1);
    emit8(OP_CLOSE);
    return;
  }
  do {
    acceptOp(O_HASH);
    expr();
    emit8(OP_CLOSE);
  } while (acceptOp(O_COMMA));
}


void FabBasic::stData()
{
  next();
  if (isStatementEnd())
    return;
  do {
    bool neg = false;
    if (acceptOp(O_MINUS))
      neg = true;
    else
      acceptOp(O_PLUS);
    auto & t = tok();
    if (t.type == T_INT) {
      m_data.push_back(BasicValue(neg ? -t.ivalue : t.ivalue));
    } else if (t.type == T_UINT) {
      m_data.push_back(fromInt64(neg ? -(int64_t) (uint32_t) t.ivalue : (int64_t) (uint32_t) t.ivalue));
    } else if (t.type == T_FLOAT) {
      m_data.push_back(BasicValue(neg ? -t.fvalue : t.fvalue));
    } else if (t.type == T_STR && !neg) {
      char buf[256];
      decodeString(t, buf, sizeof(buf));
      m_data.push_back(BasicValue(buf));
    } else if ((t.type == T_IDENT || t.type == T_KW) && !neg) {
      m_data.push_back(BasicValue(m_source + t.start, t.len));
    } else
      compileError("Expected a number or a string");
    next();
  } while (acceptOp(O_COMMA));
}


void FabBasic::stRead()
{
  next();
  do {
    LValue lv;
    parseLValue(lv);
    emitLValuePrefix(lv);
    emit8(OP_READ);
    emitLValueStore(lv);
  } while (acceptOp(O_COMMA));
}


void FabBasic::stSwap()
{
  next();
  LValue a, b;
  parseLValue(a);
  expectOp(O_COMMA, nullptr);
  parseLValue(b);
  int t1 = newTemp(), t2 = newTemp();
  emitLValueLoad(a);
  emitStoreVar(t1);
  emitLValueLoad(b);
  emitStoreVar(t2);
  emitLValuePrefix(a);
  emitLoadVar(t2);
  emitLValueStore(a);
  emitLValuePrefix(b);
  emitLoadVar(t1);
  emitLValueStore(b);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// expressions


void FabBasic::expr()
{
  exprOr();
}


void FabBasic::exprOr()
{
  exprAnd();
  while (true) {
    if (acceptKw(K_OR)) {
      exprAnd();
      emit8(OP_OR);
    } else if (acceptKw(K_XOR)) {
      exprAnd();
      emit8(OP_XOR);
    } else if (acceptKw(K_ORELSE)) {
      int j = emitJump(OP_JNZK);
      exprAnd();
      patchJump(j, pc());
    } else
      break;
  }
}


void FabBasic::exprAnd()
{
  exprNot();
  while (true) {
    if (acceptKw(K_AND)) {
      exprNot();
      emit8(OP_AND);
    } else if (acceptKw(K_ANDALSO)) {
      int j = emitJump(OP_JZK);
      exprNot();
      patchJump(j, pc());
    } else
      break;
  }
}


void FabBasic::exprNot()
{
  if (acceptKw(K_NOT)) {
    exprNot();
    emit8(OP_NOT);
  } else
    exprCompare();
}


void FabBasic::exprCompare()
{
  exprConcat();
  while (tok().type == T_OP && tok().id >= O_EQ && tok().id <= O_GE) {
    int op = tok().id;
    next();
    exprConcat();
    static const uint8_t Ops[] = { OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE };
    emit8(Ops[op - O_EQ]);
  }
}


void FabBasic::exprConcat()
{
  exprAdd();
  while (acceptOp(O_AMP)) {
    exprAdd();
    emit8(OP_CAT);
  }
}


void FabBasic::exprAdd()
{
  exprMul();
  while (true) {
    if (acceptOp(O_PLUS)) {
      exprMul();
      emit8(OP_ADD);
    } else if (acceptOp(O_MINUS)) {
      exprMul();
      emit8(OP_SUB);
    } else
      break;
  }
}


void FabBasic::exprMul()
{
  exprUnary();
  while (true) {
    if (acceptOp(O_MUL)) {
      exprUnary();
      emit8(OP_MUL);
    } else if (acceptOp(O_DIV)) {
      exprUnary();
      emit8(OP_DIV);
    } else if (acceptOp(O_IDIV)) {
      exprUnary();
      emit8(OP_IDIV);
    } else if (acceptKw(K_MOD)) {
      exprUnary();
      emit8(OP_MOD);
    } else
      break;
  }
}


void FabBasic::exprUnary()
{
  if (acceptOp(O_MINUS)) {
    // negative literal (not followed by ^)
    if ((tok().type == T_INT || tok().type == T_UINT || tok().type == T_FLOAT) && !isOp(O_POW, 1)) {
      if (tok().type == T_INT)
        emitInt(-tok().ivalue);
      else if (tok().type == T_UINT && (uint32_t) tok().ivalue == 0x80000000)
        emitInt(INT32_MIN);
      else {
        float f = tok().type == T_UINT ? -(float) (uint32_t) tok().ivalue : -tok().fvalue;
        uint32_t u;
        memcpy(&u, &f, 4);
        emit8(OP_PUSHF);
        emit32(u);
      }
      next();
      return;
    }
    exprUnary();
    emit8(OP_NEG);
  } else if (acceptOp(O_PLUS))
    exprUnary();
  else
    exprPower();
}


void FabBasic::exprPower()
{
  exprPrimary();
  if (acceptOp(O_POW)) {
    exprUnary();
    emit8(OP_POW);
  }
}


void FabBasic::exprPrimary()
{
  auto & t = tok();
  switch (t.type) {
    case T_INT:
      emitInt(t.ivalue);
      next();
      return;
    case T_UINT:
      emit8(OP_PUSHU);
      emit32((uint32_t) t.ivalue);
      next();
      return;
    case T_FLOAT:
    {
      uint32_t u;
      memcpy(&u, &t.fvalue, 4);
      emit8(OP_PUSHF);
      emit32(u);
      next();
      return;
    }
    case T_STR:
    {
      char buf[512];
      decodeString(t, buf, sizeof(buf));
      emitString(buf, (int) strlen(buf));
      next();
      postfix({ VT_ANY, 0 }, false);
      return;
    }
    case T_IDENT:
      identifierExpr();
      return;
    case T_KW:
      if (t.id == K_TRUE) {
        emitInt(-1);
        next();
        return;
      }
      if (t.id == K_FALSE) {
        emitInt(0);
        next();
        return;
      }
      break;
    case T_OP:
      if (t.id == O_LPAR) {
        next();
        expr();
        expectOp(O_RPAR, nullptr);
        postfix({ VT_ANY, 0 }, false);
        return;
      }
      if (t.id == O_LBRK) {
        next();
        int n = 0;
        if (!isOp(O_RBRK)) {
          do {
            expr();
            ++n;
          } while (acceptOp(O_COMMA));
        }
        expectOp(O_RBRK, nullptr);
        if (n > 0xffff)
          compileError("Too many elements");
        emit8(OP_MKARR);
        emit16(n);
        postfix({ VT_ANY, 0 }, false);
        return;
      }
      if (t.id == O_HASH) {
        next();
        exprPrimary();
        return;
      }
      break;
    default:
      break;
  }
  char n[48];
  tokName(t, n);
  compileError("Expected an expression, found %s", n);
}


void FabBasic::identifierExpr()
{
  char name[32];
  upperName(name, m_source + tok().start, tok().len);
  next();
  bool paren = isOp(O_LPAR);
  int l = findLocal(name);
  if (l >= 0) {
    emitLoadVar(l | REF_LOCAL);
    postfix({ m_locals[l].type, 0 }, true);
    return;
  }
  int f = findFunction(name);
  if (f >= 0) {
    int argc = 0, firstRef = (int) m_refArgs.size();
    if (paren) {
      next();
      if (!isOp(O_RPAR)) {
        do {
          argument(f, argc);
          ++argc;
        } while (acceptOp(O_COMMA));
      }
      expectOp(O_RPAR, nullptr);
    }
    if (m_pass == 2) {
      if (!m_funcs[f].isFunction)
        compileError("%s is a SUB: it has no value", name);
      if (argc != m_funcs[f].params)
        compileError("%s needs %d argument%s", name, m_funcs[f].params, m_funcs[f].params == 1 ? "" : "s");
    }
    emitCall(f, argc, firstRef);
    postfix({ m_funcs[f].isFunction ? (int) m_funcs[f].retType : (int) VT_ANY, 0 }, false);
    return;
  }
  int g = findGlobal(name);
  if (g >= 0) {
    emitLoadVar(g);
    postfix({ m_globalNames[g].type, 0 }, true);
    return;
  }
  int nat = findNative(name);
  if (nat >= 0) {
    auto & nv = m_natives[nat];
    if (!(nv.flags & BasicFunction)) {
      m_tokPos -= 1;
      compileError("%s is a command: it has no value", name);
    }
    useNative(name, nv.flags);
    int argc = 0;
    if (paren) {
      next();
      if (!isOp(O_RPAR)) {
        do {
          expr();
          ++argc;
        } while (acceptOp(O_COMMA));
      }
      expectOp(O_RPAR, nullptr);
    }
    if (argc < nv.minArgs || (nv.maxArgs >= 0 && argc > nv.maxArgs)) {
      m_tokPos -= 1;
      compileError("Wrong number of arguments for %s", name);
    }
    emit8(OP_NATIVE);
    emit16(nat);
    emit8(argc);
    postfix({ VT_ANY, 0 }, false);
    return;
  }
  if (isOp(O_LBRK) || isOp(O_DOT)) {
    if (m_pass == 2) {
      m_tokPos -= 1;
      compileError("%s not declared (use DIM)", name);
    }
    // pass 1: may be a global variable declared later
    emitLoadVar(0);
    postfix({ VT_ANY, 0 }, false);
    return;
  }
  if (paren) {
    if (m_pass == 2) {
      m_tokPos -= 1;
      compileError("Unknown function or array %s", name);
    }
    // pass 1: may be a FUNCTION defined later or a global array declared later
    next();
    int argc = 0;
    if (!isOp(O_RPAR)) {
      do {
        expr();
        ++argc;
      } while (acceptOp(O_COMMA));
    }
    expectOp(O_RPAR, nullptr);
    emit8(OP_CALL);
    emit16(0);
    emit8(argc);
    postfix({ VT_ANY, 0 }, false);
    return;
  }
  // new variable
  emitLoadVar(resolveVar(name, true));
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// virtual machine


void FabBasic::restart()
{
  closeFiles();
  for (int i = 0; m_stack && i < m_sp; ++i)
    m_stack[i].clear();
  for (int i = 0; i < m_globalsCount; ++i) {
    m_globals[i] = defaultValue(m_globalNames[i].type);
  }
  m_sp          = 0;
  m_fp          = 0;
  m_pc          = 0;
  m_channel     = 0;
  m_column      = 0;
  m_dataPos     = 0;
  m_finished    = m_code.empty();
  m_stopRequest = false;
  m_errorMsg[0] = 0;
  m_errorLine   = 0;
}


int FabBasic::lineOfPC(uint32_t pc)
{
  int lo = 0, hi = (int) m_lines.size() / 2 - 1, line = 0;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (m_lines[mid * 2] <= pc) {
      line = m_lines[mid * 2 + 1];
      lo = mid + 1;
    } else
      hi = mid - 1;
  }
  return line;
}


int FabBasic::currentLine()
{
  return lineOfPC(m_instrPC);
}


bool FabBasic::runtimeError(char const * format, ...)
{
  if (format) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(m_errorMsg, sizeof(m_errorMsg), format, ap);
    va_end(ap);
  }
  m_errorLine = lineOfPC(m_instrPC);
  return false;
}


void FabBasic::output(char const * text, int length)
{
  if (m_channel) {
    FILE * f = channelFile(m_channel, true);
    if (f)
      fwrite(text, 1, length, f);
    return;
  }
  for (int i = 0; i < length; ++i)
    m_column = (text[i] == '\n') ? 0 : m_column + 1;
  m_host->write(text, length);
}


bool FabBasic::printValue(BasicValue const & value)
{
  // elements and fields: strings in quotes
  auto printItem = [&](BasicValue const & item) {
    if (item.isString())
      output("\"", 1);
    printValue(item);
    if (item.isString())
      output("\"", 1);
  };
  if (value.isArray()) {
    output("[", 1);
    for (int i = 0; i < value.count(); ++i) {
      if (i)
        output(", ", 2);
      BasicValue item = value.item(i);
      printItem(item);
    }
    output("]", 1);
  } else if (value.isStruct()) {
    // {name: "Ann", age: 30}
    auto s = value.m_struct;
    output("{", 1);
    for (int i = 0; i < s->count; ++i) {
      if (i)
        output(", ", 2);
      if (s->type < (int) m_types.size() && i < (int) m_types[s->type].fields.size()) {
        auto & f = m_types[s->type].fields[i];
        output(f.name, (int) strlen(f.name));
        output(": ", 2);
      }
      printItem(s->fields[i]);
    }
    output("}", 1);
  } else if (value.isString())
    output(value.str(), value.strLength());
  else {
    char buf[24];
    int len = value.format(buf, sizeof(buf));
    output(buf, len);
  }
  return true;
}


FILE * FabBasic::channelFile(int n, bool forWrite)
{
  if (n < 1 || n > MaxFiles || !m_files[n - 1]) {
    runtimeError("File #%d is not open", n);
    return nullptr;
  }
  (void) forWrite;
  return m_files[n - 1];
}


bool FabBasic::readInputLine(BasicValue & result)
{
  char buf[256];
  if (m_channel) {
    FILE * f = channelFile(m_channel, false);
    if (!f)
      return false;
    if (!fgets(buf, sizeof(buf), f))
      return runtimeError("Input past end of file #%d", m_channel);
    int len = (int) strlen(buf);
    // line longer than the buffer: skip the rest
    if (len == sizeof(buf) - 1 && buf[len - 1] != '\n') {
      int c;
      while ((c = fgetc(f)) != EOF && c != '\n')
        ;
    }
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
      buf[--len] = 0;
    result = BasicValue(buf, len);
    return true;
  }
  if (!m_host->readLine(buf, sizeof(buf))) {
    m_stopRequest = true;
    return false;
  }
  m_column = 0;
  result = BasicValue(buf);
  return true;
}


// converts text to a number (VAL)
static BasicValue textToNumber(char const * s, bool * isNumber = nullptr)
{
  while (*s == ' ' || *s == '\t')
    ++s;
  bool neg = false;
  if (*s == '-' || *s == '+') {
    neg = *s == '-';
    ++s;
  }
  bool isFloat, isUInt;
  int32_t iv = 0;
  float fv = 0;
  int len = parseNumber(s, &isFloat, &isUInt, &iv, &fv);
  if (isNumber) {
    char const * e = s + len;
    while (*e == ' ' || *e == '\t')
      ++e;
    *isNumber = len > 0 && *e == 0;
  }
  if (len == 0)
    return BasicValue(0);
  if (isFloat)
    return BasicValue(neg ? -fv : fv);
  if (isUInt)
    return fromInt64(neg ? -(int64_t) (uint32_t) iv : (int64_t) (uint32_t) iv);
  return BasicValue(neg ? -iv : iv);
}


static bool isTrue(BasicValue const & v)
{
  switch (v.type()) {
    case BasicType::Int:
    case BasicType::UInt:   return v.toInt() != 0;
    case BasicType::Float:  return v.toFloat() != 0.0f;
    case BasicType::String: return v.strLength() > 0;
    default:                return true;
  }
}


static BasicValue toText(BasicValue const & v)
{
  if (v.isString())
    return v;
  char buf[24];
  int len = v.format(buf, sizeof(buf));
  return BasicValue(buf, len);
}


static BasicValue concat(BasicValue const & a, BasicValue const & b)
{
  BasicValue sa = toText(a), sb = toText(b);
  int la = sa.strLength(), lb = sb.strLength();
  BasicValue r = BasicValue::newString(la + lb);
  if (r.isString()) {
    memcpy(r.strData(), sa.str(), la);
    memcpy(r.strData() + la, sb.str(), lb);
  }
  return r;
}


// a = a op b (a and b on the stack)
bool FabBasic::opArith(int op)
{
  BasicValue & a = m_stack[m_sp - 2];
  BasicValue & b = m_stack[m_sp - 1];
  if (op == OP_CAT || (op == OP_ADD && (a.isString() || b.isString()))) {
    if (a.isArray() || b.isArray() || a.isStruct() || b.isStruct())
      return runtimeError("Type mismatch");
    BasicValue r = concat(a, b);
    if (!r.isString())
      return runtimeError("Out of memory");
    a = std::move(r);
    b.clear();
    --m_sp;
    return true;
  }
  if (!a.isNumber() || !b.isNumber())
    return runtimeError("Type mismatch");
  if (op == OP_AND || op == OP_OR || op == OP_XOR) {
    int x = a.toInt(), y = b.toInt();
    int v = op == OP_AND ? (x & y) : op == OP_OR ? (x | y) : (x ^ y);
    // the result is unsigned when an operand is
    a = a.type() == BasicType::UInt || b.type() == BasicType::UInt ? BasicValue::fromUnsigned((uint32_t) v) : BasicValue(v);
    --m_sp;
    return true;
  }
  if (a.isInt() && b.isInt()) {
    int32_t x = a.toInt(), y = b.toInt(), r;
    switch (op) {
      case OP_ADD:
        if (__builtin_add_overflow(x, y, &r))
          a = fromInt64((int64_t) x + y);
        else
          a = r;
        break;
      case OP_SUB:
        if (__builtin_sub_overflow(x, y, &r))
          a = fromInt64((int64_t) x - y);
        else
          a = r;
        break;
      case OP_MUL:
        if (__builtin_mul_overflow(x, y, &r))
          a = fromInt64((int64_t) x * y);
        else
          a = r;
        break;
      case OP_DIV:
        if (y == 0)
          return runtimeError("Division by zero");
        if (x % y == 0 && !(x == (int32_t) 0x80000000 && y == -1))
          a = x / y;
        else
          a = BasicValue((float) x / (float) y);
        break;
      case OP_IDIV:
        if (y == 0)
          return runtimeError("Division by zero");
        a = (x == (int32_t) 0x80000000 && y == -1) ? x : x / y;
        break;
      case OP_MOD:
        if (y == 0)
          return runtimeError("Division by zero");
        a = (y == -1) ? 0 : x % y;
        break;
      case OP_POW:
      {
        if (y >= 0 && y < 64) {
          int64_t p = 1;
          bool ok = true;
          for (int i = 0; i < y && ok; ++i) {
            p *= x;
            if (p > 4294967295LL || p < -4294967295LL)
              ok = false;
          }
          if (ok) {
            a = fromInt64(p);
            break;
          }
        }
        a = BasicValue(powf((float) x, (float) y));
        break;
      }
    }
  } else if (a.isInteger() && b.isInteger() && op != OP_POW) {
    // at least one unsigned integer above 2147483647
    int64_t x = a.toInt64(), y = b.toInt64();
    if ((op == OP_DIV || op == OP_IDIV || op == OP_MOD) && y == 0)
      return runtimeError("Division by zero");
    switch (op) {
      case OP_ADD:  a = fromInt64(x + y); break;
      case OP_SUB:  a = fromInt64(x - y); break;
      case OP_IDIV: a = fromInt64(x / y); break;
      case OP_MOD:  a = fromInt64(x % y); break;
      case OP_DIV:  a = x % y == 0 ? fromInt64(x / y) : BasicValue((float) x / (float) y); break;
      case OP_MUL:
      {
        int64_t p;
        a = __builtin_mul_overflow(x, y, &p) ? BasicValue((float) x * (float) y) : fromInt64(p);
        break;
      }
    }
  } else {
    float x = a.toFloat(), y = b.toFloat();
    switch (op) {
      case OP_ADD: a = BasicValue(x + y); break;
      case OP_SUB: a = BasicValue(x - y); break;
      case OP_MUL: a = BasicValue(x * y); break;
      case OP_DIV:
        if (y == 0.0f)
          return runtimeError("Division by zero");
        a = BasicValue(x / y);
        break;
      case OP_IDIV:
      {
        int iy = b.toInt();
        if (iy == 0)
          return runtimeError("Division by zero");
        a = a.toInt() / iy;
        break;
      }
      case OP_MOD:
        if (y == 0.0f)
          return runtimeError("Division by zero");
        a = BasicValue(fmodf(x, y));
        break;
      case OP_POW:
        a = BasicValue(powf(x, y));
        break;
    }
  }
  --m_sp;
  return true;
}


static char const * kindOf(BasicValue const & v)
{
  switch (v.type()) {
    case BasicType::String: return "a string";
    case BasicType::Array:  return "an array";
    case BasicType::Struct: return "a structure";
    default:                return "a number";
  }
}


// same type and same value of every field (arrays: element by element)
bool FabBasic::sameStruct(BasicValue const & a, BasicValue const & b, int depth)
{
  if (a.isNumber() && b.isNumber())
    return a.isInteger() && b.isInteger() ? a.toInt64() == b.toInt64() : a.toFloat() == b.toFloat();
  if (a.type() != b.type() || depth > 16)
    return false;
  if (a.isString())
    return strcmp(a.str(), b.str()) == 0;
  if (a.isArray()) {
    if (a.dimensions() != b.dimensions())
      return false;
    for (int i = 0; i < a.dimensions(); ++i)
      if (a.dimensionSize(i) != b.dimensionSize(i))
        return false;
    for (int i = 0; i < a.count(); ++i)
      if (!sameStruct(a.item(i), b.item(i), depth + 1))
        return false;
    return true;
  }
  if (a.m_struct->type != b.m_struct->type)
    return false;
  for (int i = 0; i < a.m_struct->count; ++i)
    if (!sameStruct(a.m_struct->fields[i], b.m_struct->fields[i], depth + 1))
      return false;
  return true;
}


bool FabBasic::opCompare(int op)
{
  BasicValue & a = m_stack[m_sp - 2];
  BasicValue & b = m_stack[m_sp - 1];
  int c;
  if (a.isNumber() && b.isNumber()) {
    if (a.isInt() && b.isInt())
      c = a.toInt() < b.toInt() ? -1 : (a.toInt() > b.toInt() ? 1 : 0);
    else if (a.isInteger() && b.isInteger())
      c = a.toInt64() < b.toInt64() ? -1 : (a.toInt64() > b.toInt64() ? 1 : 0);
    else {
      float x = a.toFloat(), y = b.toFloat();
      c = x < y ? -1 : (x > y ? 1 : 0);
    }
  } else if (a.isString() && b.isString())
    c = strcmp(a.str(), b.str());
  else if (a.type() == b.type() && (op == OP_EQ || op == OP_NE))
    c = a.isArray() ? (a.m_array == b.m_array ? 0 : 1) : (sameStruct(a, b, 0) ? 0 : 1);
  else
    return runtimeError("Type mismatch: can't compare %s and %s", kindOf(a), kindOf(b));
  bool r;
  switch (op) {
    case OP_EQ: r = c == 0; break;
    case OP_NE: r = c != 0; break;
    case OP_LT: r = c < 0;  break;
    case OP_GT: r = c > 0;  break;
    case OP_LE: r = c <= 0; break;
    default:    r = c >= 0; break;
  }
  b.clear();
  a = r ? -1 : 0;
  --m_sp;
  return true;
}


// position of an element from its indexes (as many as the dimensions), with bounds check
bool FabBasic::arrayPosition(BasicValue const & array, BasicValue * idx, int * pos)
{
  int n = array.dimensions(), p = 0;
  for (int i = 0; i < n; ++i) {
    if (!idx[i].isNumber())
      return runtimeError("Index must be a number");
    int v = idx[i].toInt();
    int size = array.dimensionSize(i);
    if (v < 0 || v >= size)
      return runtimeError("Index %d out of range (0 to %d)", v, size - 1);
    p = p * size + v;
  }
  *pos = p;
  return true;
}


// value = value[idx...]: elements of arrays (also arrays inside arrays) and characters of strings
bool FabBasic::loadIndexed(BasicValue & value, BasicValue * idx, int n)
{
  int done = 0;
  while (done < n) {
    BasicValue v;
    if (value.isArray()) {
      int dims = value.dimensions(), pos;
      if (n - done < dims)
        return runtimeError("Wrong number of indexes (%d instead of %d)", n, done + dims);
      if (!arrayPosition(value, idx + done, &pos))
        return false;
      v = value.item(pos);
      done += dims;
    } else if (value.isString()) {
      if (!idx[done].isNumber())
        return runtimeError("Index must be a number");
      int i = idx[done].toInt(), len = value.strLength();
      if (i < 0 || i >= len)
        return len ? runtimeError("Index %d out of range (0 to %d)", i, len - 1)
                   : runtimeError("Index %d out of range (the string is empty)", i);
      v = BasicValue(value.str() + i, 1);
      ++done;
    } else {
      if (done)
        return runtimeError("Wrong number of indexes (%d instead of %d)", n, done);
      return runtimeError("Not an array or a string (use DIM)");
    }
    value = std::move(v);
  }
  return true;
}


// slot[idx...] = value
bool FabBasic::storeIndexed(BasicValue & slot, BasicValue * idx, int n, BasicValue & value)
{
  if (slot.isArray()) {
    int dims = slot.dimensions(), pos;
    if (n < dims)
      return runtimeError("Wrong number of indexes (%d instead of %d)", n, dims);
    if (!arrayPosition(slot, idx, &pos))
      return false;
    if (n > dims) {
      // array or string inside the array
      BasicValue item = slot.item(pos);
      if (!item.isArray() && !item.isString())
        return runtimeError("Wrong number of indexes (%d instead of %d)", n, dims);
      bool isString = item.isString();
      if (!storeIndexed(item, idx + dims, n - dims, value))
        return false;
      if (isString)
        slot.setItem(pos, item);
      return true;
    }
    return storeItem(slot, pos, value);
  }
  if (slot.isString()) {
    if (n != 1)
      return runtimeError("Wrong number of indexes (%d instead of 1)", n);
    return storeChar(slot, idx[0], value);
  }
  return runtimeError("Not an array or a string (use DIM)");
}


// element of an array, by position = value
bool FabBasic::storeItem(BasicValue & array, int pos, BasicValue & value)
{
  int type = array.m_array->elemType;
  if (type != VT_ANY && !convertValue(value, type))
    return false;
  if (packedSize(type))
    array.setItem(pos, value);
  else if (!sameObject(value, array.m_array->items[pos])) {
    if (!ownValue(value))
      return false;
    array.m_array->items[pos] = std::move(value);
  }
  return true;
}


// the same structure or array, not an equal one (it happens when a ref parameter goes back to its variable)
bool FabBasic::sameObject(BasicValue const & a, BasicValue const & b)
{
  return (a.isStruct() && b.isStruct() && a.m_struct == b.m_struct) || (a.isArray() && b.isArray() && a.m_array == b.m_array);
}


// slot[index] = character (a one character string or a code)
bool FabBasic::storeChar(BasicValue & slot, BasicValue const & index, BasicValue const & value)
{
  if (!index.isNumber())
    return runtimeError("Index must be a number");
  int i = index.toInt(), len = slot.strLength();
  if (i < 0 || i >= len)
    return len ? runtimeError("Index %d out of range (0 to %d)", i, len - 1)
               : runtimeError("Index %d out of range (the string is empty)", i);
  int c = value.isString() && value.strLength() == 1 ? (unsigned char) value.str()[0] : value.isNumber() ? value.toInt() : -1;
  if (c < 1 || c > 255)
    return runtimeError("A character of a string must be one character or a code (1 to 255)");
  if (slot.m_string->refs > 1) {
    // shared with other variables: change a copy
    BasicValue copy(slot.str(), len);
    if (!copy.isString())
      return runtimeError("Out of memory");
    slot = std::move(copy);
  }
  slot.m_string->data[i] = (char) c;
  return true;
}


// converts a value to a declared type: numbers between integers and FLOAT (rounded, with range check), numbers to
// STRING and CHAR. A string or an array in a numeric variable is an error
bool FabBasic::convertValue(BasicValue & value, int type)
{
  static const struct { int32_t min; uint32_t max; } Ranges[] = {
    { INT32_MIN, INT32_MAX }, { 0, 0 }, { 0, 0 }, { -128, 127 }, { 0, 255 }, { -32768, 32767 }, { 0, 65535 }, { 0, UINT32_MAX },
  };
  switch (type) {
    case VT_ANY:
      return true;
    case VT_INT:
      if (value.isInt())
        return true;
      [[fallthrough]];
    case VT_INT8:
    case VT_UINT8:
    case VT_INT16:
    case VT_UINT16:
    case VT_UINT32:
      if (value.isNumber()) {
        int64_t v;
        bool ok = true;
        if (value.isFloat()) {
          float f = roundf(value.toFloat());
          ok = f >= -2147483648.0f && f < 4294967296.0f;
          v  = ok ? (int64_t) f : 0;
        } else
          v = value.toInt64();
        auto & range = Ranges[type - VT_INT];
        if (!ok || v < range.min || v > (int64_t) range.max) {
          char buf[24], tn[32];
          value.format(buf, sizeof(buf));
          typeName(type, tn);
          return runtimeError("Overflow: %s doesn't fit in %s %s", buf, tn[0] == 'I' ? "an" : "a", tn);
        }
        value = fromInt64(v);
        return true;
      }
      break;
    case VT_FLOAT:
      if (value.isInteger()) {
        value = BasicValue(value.toFloat());
        return true;
      }
      if (value.isFloat())
        return true;
      break;
    case VT_STRING:
      if (value.isString())
        return true;
      if (value.isNumber()) {
        char buf[32];
        value.format(buf, sizeof(buf));
        value = BasicValue(buf);
        return true;
      }
      break;
    case VT_CHAR:
      if (value.isString()) {
        if (value.strLength() <= 1)
          return true;
        return runtimeError("A string of %d characters doesn't fit in a CHAR", value.strLength());
      }
      if (value.isNumber()) {
        // code of the character, 0 = no character
        int c = value.toInt();
        if (c < 0 || c > 255)
          return runtimeError("Overflow: %d is not the code of a character (0 to 255)", c);
        char ch = (char) c;
        value = BasicValue(&ch, c ? 1 : 0);
        return true;
      }
      break;
    default:
      if (value.isStruct() && value.m_struct->type == type - VT_STRUCT)
        return true;
      break;
  }
  char tn[32], vn[48];
  typeName(type, tn);
  if (value.isStruct() && value.m_struct->type < (int) m_types.size())
    snprintf(vn, sizeof(vn), "a %s", m_types[value.m_struct->type].name);
  else
    strcpy(vn, kindOf(value));
  return runtimeError("Type mismatch: %s can't be stored as %s", vn, tn);
}


// initial value of a variable (structures are created by DIM)
BasicValue FabBasic::defaultValue(int type)
{
  switch (type) {
    case VT_STRING:
    case VT_CHAR:
      return m_empty;
    case VT_FLOAT:
      return BasicValue(0.0f);
    default:
      return BasicValue();
  }
}


// new structure of m_types[type], an integer 0 when there is not enough memory
BasicValue FabBasic::newInstance(int type)
{
  BasicValue r;
  auto & fields = m_types[type].fields;
  int count = (int) fields.size();
  auto s = (BasicStruct *) basicAlloc(sizeof(BasicStruct) + count * sizeof(BasicValue));
  if (!s)
    return r;
  s->refs  = 1;
  s->count = count;
  s->type  = type;
  for (int i = 0; i < count; ++i)
    new (&s->fields[i]) BasicValue();
  r.m_type   = BasicType::Struct;
  r.m_struct = s;
  for (int i = 0; i < count; ++i) {
    auto & f = fields[i];
    if (f.dims) {
      int sizes[4] = { (int) f.sizes[0], (int) f.sizes[1], (int) f.sizes[2], (int) f.sizes[3] };
      s->fields[i] = newTypedArray(f.dims, sizes, f.type);
      if (!s->fields[i].isArray())
        return BasicValue();
    } else if (f.type >= VT_STRUCT) {
      s->fields[i] = newInstance(f.type - VT_STRUCT);
      if (!s->fields[i].isStruct())
        return BasicValue();
    } else
      s->fields[i] = defaultValue(f.type);
  }
  return r;
}


// new array of a declared type, with the initial values; an integer 0 when there is not enough memory
BasicValue FabBasic::newTypedArray(int dimensions, int const * sizes, int type)
{
  BasicValue r;
  auto a = newBasicArray(dimensions, sizes, type);
  if (!a)
    return r;
  r.m_type  = BasicType::Array;
  r.m_array = a;
  if (type == VT_STRING)
    for (int i = 0; i < a->count; ++i)
      a->items[i] = m_empty;
  else if (type >= VT_STRUCT)
    for (int i = 0; i < a->count; ++i) {
      a->items[i] = newInstance(type - VT_STRUCT);
      if (!a->items[i].isStruct())
        return BasicValue();
    }
  return r;
}


// replaces a structure (or an array inside it) with a copy of everything it contains
bool FabBasic::copyValue(BasicValue & value, int depth)
{
  if (!value.isStruct() && !value.isArray())
    return true;
  if (depth > 16)
    return runtimeError("Structure too complex to copy");
  BasicValue * src, * dst;
  BasicValue r;
  int count;
  if (value.isStruct()) {
    auto s = value.m_struct;
    count  = s->count;
    auto d = (BasicStruct *) basicAlloc(sizeof(BasicStruct) + count * sizeof(BasicValue));
    if (!d)
      return runtimeError("Out of memory");
    d->refs  = 1;
    d->count = count;
    d->type  = s->type;
    for (int i = 0; i < count; ++i)
      new (&d->fields[i]) BasicValue();
    r.m_type   = BasicType::Struct;
    r.m_struct = d;
    src = s->fields;
    dst = d->fields;
  } else {
    auto s = value.m_array;
    count  = s->count;
    int sizes[4] = { (int) s->sizes[0], (int) s->sizes[1], (int) s->sizes[2], (int) s->sizes[3] };
    auto d = newBasicArray(s->dims, sizes, s->elemType);
    if (!d)
      return runtimeError("Out of memory");
    r.m_type  = BasicType::Array;
    r.m_array = d;
    if (int psize = packedSize(s->elemType)) {
      memcpy((void *) d->items, (void const *) s->items, (size_t) count * psize);
      count = 0;
    }
    src = s->items;
    dst = d->items;
  }
  for (int i = 0; i < count; ++i) {
    dst[i] = src[i];
    if (!copyValue(dst[i], depth + 1))
      return false;
  }
  value = std::move(r);
  return true;
}


// before storing a value: a structure used somewhere else is copied (structures are assigned by value)
bool FabBasic::ownValue(BasicValue & value)
{
  if (value.isStruct() && value.m_struct->refs > 1)
    return copyValue(value);
  return true;
}


// prepares a value for a field: declared type, own copy of arrays and structures
bool FabBasic::convertField(BasicValue & value, StructField const & field)
{
  if (!field.dims) {
    if (field.type != VT_ANY && !convertValue(value, field.type))
      return false;
    return ownValue(value);
  }
  if (!value.isArray())
    return runtimeError("Type mismatch: %s can't be stored in the array %s", kindOf(value), field.name);
  if (value.m_array->elemType == field.type)
    return copyValue(value);
  auto s = value.m_array;
  int sizes[4] = { (int) s->sizes[0], (int) s->sizes[1], (int) s->sizes[2], (int) s->sizes[3] };
  BasicValue r;
  auto d = newBasicArray(s->dims, sizes, field.type);
  if (!d)
    return runtimeError("Out of memory");
  r.m_type  = BasicType::Array;
  r.m_array = d;
  for (int i = 0; i < s->count; ++i) {
    BasicValue v = value.item(i);
    if (!convertValue(v, field.type) || !copyValue(v))
      return false;
    r.setItem(i, v);
  }
  value = std::move(r);
  return true;
}


// field of a structure value, nullptr (with a runtime error) when it doesn't exist
BasicValue * FabBasic::structField(BasicValue const & value, int nameId, StructField const * * field)
{
  if (!value.isStruct()) {
    runtimeError("Not a structure (%s): it has no field %s", kindOf(value), m_fieldNames[nameId].text);
    return nullptr;
  }
  auto s = value.m_struct;
  if (s->type < (int) m_types.size()) {
    auto & t = m_types[s->type];
    for (int i = 0; i < s->count && i < (int) t.fields.size(); ++i)
      if (t.fields[i].nameId == nameId) {
        if (field)
          *field = &t.fields[i];
        return &s->fields[i];
      }
    runtimeError("%s has no field %s", t.name, m_fieldNames[nameId].text);
  } else
    runtimeError("Unknown structure");
  return nullptr;
}


BasicValue * FabBasic::field(BasicValue const & value, char const * name)
{
  int id = findFieldName(name);
  if (id < 0 || !value.isStruct() || value.m_struct->type >= (int) m_types.size())
    return nullptr;
  auto & fields = m_types[value.m_struct->type].fields;
  for (int i = 0; i < (int) fields.size(); ++i)
    if (fields[i].nameId == id)
      return &value.m_struct->fields[i];
  return nullptr;
}


BasicValue FabBasic::newStruct(char const * typeName)
{
  int type = findType(typeName);
  return type >= 0 && m_types[type].defined ? newInstance(type) : BasicValue();
}


bool FabBasic::callFunction(int func, int argc)
{
  if (func < 0 || func >= (int) m_funcs.size() || !m_funcs[func].defined)
    return runtimeError("SUB or FUNCTION not defined");
  auto & f = m_funcs[func];
  if (argc != f.params)
    return runtimeError("%s needs %d arguments", f.name, f.params);
  if (m_fp >= m_maxFrames)
    return runtimeError("Too many nested calls (stack overflow)");
  int locals = (int) f.localTypes.size();
  if (m_sp - argc + locals + 32 > m_stackSize)
    return runtimeError("Out of stack space");
  // parameters with a declared type
  for (int i = 0; i < argc; ++i)
    if (f.localTypes[i] != VT_ANY && !convertValue(m_stack[m_sp - argc + i], f.localTypes[i]))
      return false;
  Frame & fr = m_frames[m_fp++];
  fr.retPC = m_pc;
  fr.bp    = m_sp - argc;
  fr.func  = func;
  for (int i = argc; i < locals; ++i)
    m_stack[m_sp++] = defaultValue(f.localTypes[i]);
  m_pc = f.entry;
  return true;
}


bool FabBasic::callNative(int native, int argc)
{
  auto & n = m_natives[native];
  BasicValue result;
  m_errorMsg[0] = 0;
  bool ok = n.func(this, &m_stack[m_sp - argc], argc, result, n.context);
  for (int i = 0; i < argc; ++i)
    m_stack[--m_sp].clear();
  if (!ok) {
    if (m_stopRequest)
      return false;
    if (!m_errorMsg[0])
      setError("Error in %s", n.name);
    return runtimeError(nullptr);
  }
  m_stack[m_sp++] = std::move(result);
  return true;
}


#define RD16(p) ((uint16_t) (code[p] | (code[(p) + 1] << 8)))
#define RD32(p) ((uint32_t) (code[p] | (code[(p) + 1] << 8) | (code[(p) + 2] << 16) | ((uint32_t) code[(p) + 3] << 24)))


BasicResult FabBasic::run(int maxSteps)
{
  if (m_finished)
    return m_errorMsg[0] ? BasicResult::Error : BasicResult::Finished;
  m_stopRequest = false;
  uint8_t const * code = m_code.data();
  int steps = 0;
  int pollCounter = 0;

  #define VAR(ref) ((ref) & REF_LOCAL ? m_stack[(m_fp ? m_frames[m_fp - 1].bp : 0) + ((ref) & 0x7fff)] : m_globals[(ref)])
  #define FAIL() goto error

  while (true) {

    if (++pollCounter >= 1000) {
      pollCounter = 0;
      if (!m_host->poll())
        m_stopRequest = true;
      if (m_stopRequest)
        return BasicResult::Stopped;
    }
    if (maxSteps && ++steps > maxSteps)
      return BasicResult::Running;

    if (m_sp > m_stackSize - 8) {
      m_instrPC = m_pc;
      runtimeError("Out of stack space");
      FAIL();
    }

    m_instrPC = m_pc;
    uint8_t op = code[m_pc++];

    switch (op) {

      case OP_HALT:
        m_finished = true;
        closeFiles();
        return BasicResult::Finished;

      case OP_PUSHI:
        m_stack[m_sp++] = (int32_t) RD32(m_pc);
        m_pc += 4;
        break;

      case OP_PUSHI8:
        m_stack[m_sp++] = (int) (int8_t) code[m_pc++];
        break;

      case OP_PUSHU:
        m_stack[m_sp++] = BasicValue::fromUnsigned(RD32(m_pc));
        m_pc += 4;
        break;

      case OP_PUSHF:
      {
        uint32_t u = RD32(m_pc);
        float f;
        memcpy(&f, &u, 4);
        m_stack[m_sp++] = BasicValue(f);
        m_pc += 4;
        break;
      }

      case OP_PUSHS:
        m_stack[m_sp++] = m_strings[RD16(m_pc)];
        m_pc += 2;
        break;

      case OP_LOADG:
        m_stack[m_sp++] = m_globals[RD16(m_pc)];
        m_pc += 2;
        break;

      case OP_STOREG:
        if (m_stack[m_sp - 1].isStruct() && !sameObject(m_stack[m_sp - 1], m_globals[RD16(m_pc)]) && !ownValue(m_stack[m_sp - 1]))
          FAIL();
        m_globals[RD16(m_pc)] = std::move(m_stack[--m_sp]);
        m_pc += 2;
        break;

      case OP_LOADL:
        m_stack[m_sp] = m_stack[m_frames[m_fp - 1].bp + RD16(m_pc)];
        ++m_sp;
        m_pc += 2;
        break;

      case OP_STOREL:
        if (m_stack[m_sp - 1].isStruct() && !sameObject(m_stack[m_sp - 1], m_stack[m_frames[m_fp - 1].bp + RD16(m_pc)]) && !ownValue(m_stack[m_sp - 1]))
          FAIL();
        m_stack[m_frames[m_fp - 1].bp + RD16(m_pc)] = std::move(m_stack[--m_sp]);
        m_pc += 2;
        break;

      case OP_POP:
        m_stack[--m_sp].clear();
        break;

      case OP_ADD:
      case OP_SUB:
      case OP_MUL:
      {
        BasicValue & a = m_stack[m_sp - 2];
        BasicValue & b = m_stack[m_sp - 1];
        int32_t r;
        if (a.isInt() && b.isInt()) {
          bool ovf = op == OP_ADD ? __builtin_add_overflow(a.toInt(), b.toInt(), &r) :
                     op == OP_SUB ? __builtin_sub_overflow(a.toInt(), b.toInt(), &r) :
                                    __builtin_mul_overflow(a.toInt(), b.toInt(), &r);
          if (!ovf) {
            a = r;
            --m_sp;
            break;
          }
        }
        if (!opArith(op))
          FAIL();
        break;
      }

      case OP_DIV:
      case OP_IDIV:
      case OP_MOD:
      case OP_POW:
      case OP_CAT:
      case OP_AND:
      case OP_OR:
      case OP_XOR:
        if (!opArith(op))
          FAIL();
        break;

      case OP_EQ:
      case OP_NE:
      case OP_LT:
      case OP_GT:
      case OP_LE:
      case OP_GE:
        if (!opCompare(op))
          FAIL();
        break;

      case OP_NEG:
      {
        BasicValue & a = m_stack[m_sp - 1];
        if (a.isInt())
          a = fromInt64(-(int64_t) a.toInt());
        else if (a.isInteger())
          a = fromInt64(-a.toInt64());
        else if (a.isFloat())
          a = BasicValue(-a.toFloat());
        else {
          runtimeError("Type mismatch");
          FAIL();
        }
        break;
      }

      case OP_NOT:
      {
        BasicValue & a = m_stack[m_sp - 1];
        if (!a.isNumber()) {
          runtimeError("Type mismatch");
          FAIL();
        }
        a = a.isInteger() && !a.isInt() ? BasicValue::fromUnsigned(~(uint32_t) a.toInt()) : BasicValue(~a.toInt());
        break;
      }

      case OP_JMP:
        m_pc = RD32(m_pc);
        break;

      case OP_JZ:
      {
        bool t = isTrue(m_stack[--m_sp]);
        m_stack[m_sp].clear();
        m_pc = t ? m_pc + 4 : RD32(m_pc);
        break;
      }

      case OP_JNZ:
      {
        bool t = isTrue(m_stack[--m_sp]);
        m_stack[m_sp].clear();
        m_pc = t ? RD32(m_pc) : m_pc + 4;
        break;
      }

      case OP_JZK:
        if (!isTrue(m_stack[m_sp - 1]))
          m_pc = RD32(m_pc);
        else {
          m_stack[--m_sp].clear();
          m_pc += 4;
        }
        break;

      case OP_JNZK:
        if (isTrue(m_stack[m_sp - 1]))
          m_pc = RD32(m_pc);
        else {
          m_stack[--m_sp].clear();
          m_pc += 4;
        }
        break;

      case OP_CALL:
      {
        int f = RD16(m_pc), argc = code[m_pc + 2];
        m_pc += 3;
        if (!callFunction(f, argc))
          FAIL();
        break;
      }

      case OP_NATIVE:
      {
        int n = RD16(m_pc), argc = code[m_pc + 2];
        m_pc += 3;
        if (!callNative(n, argc)) {
          if (m_stopRequest)
            return BasicResult::Stopped;
          FAIL();
        }
        code = m_code.data();
        break;
      }

      case OP_RET:
      {
        BasicValue r = std::move(m_stack[--m_sp]);
        Frame & fr = m_frames[--m_fp];
        auto & f = m_funcs[fr.func];
        int keep = f.refParams && m_fp != m_stopFP ? f.params : 0;
        while (m_sp > fr.bp + keep)
          m_stack[--m_sp].clear();
        if (keep) {
          // result, then the values of the ref parameters: the caller stores them in its variables
          int sp = fr.bp;
          for (int i = 0; i < keep; ++i) {
            BasicValue v = std::move(r);
            r = std::move(m_stack[fr.bp + i]);
            if (i == 0 || (f.refParams >> (i - 1) & 1))
              m_stack[sp++] = std::move(v);
          }
          if (f.refParams >> (keep - 1) & 1)
            m_stack[sp++] = std::move(r);
          m_sp = sp;
        } else
          m_stack[m_sp++] = std::move(r);
        m_pc = fr.retPC;
        if (m_fp == m_stopFP)
          return BasicResult::Finished;   // end of call()
        break;
      }

      case OP_INDEX:
      {
        int n = code[m_pc++];
        if (!loadIndexed(m_stack[m_sp - n - 1], &m_stack[m_sp - n], n))
          FAIL();
        for (int i = 0; i < n; ++i)
          m_stack[--m_sp].clear();
        break;
      }

      case OP_CONV:
        if (!convertValue(m_stack[m_sp - 1], code[m_pc++]))
          FAIL();
        break;

      case OP_STIDX:
      {
        BasicValue & var = VAR(RD16(m_pc));
        int n = code[m_pc + 2];
        m_pc += 3;
        if (!storeIndexed(var, &m_stack[m_sp - n - 1], n, m_stack[m_sp - 1]))
          FAIL();
        for (int i = 0; i < n + 1; ++i)
          m_stack[--m_sp].clear();
        break;
      }

      case OP_STFIDX:
      {
        int id = RD16(m_pc), n = code[m_pc + 2];
        m_pc += 3;
        StructField const * field;
        BasicValue * slot = structField(m_stack[m_sp - n - 2], id, &field);
        if (!slot || !storeIndexed(*slot, &m_stack[m_sp - n - 1], n, m_stack[m_sp - 1]))
          FAIL();
        for (int i = 0; i < n + 2; ++i)
          m_stack[--m_sp].clear();
        break;
      }

      case OP_FIELD:
      {
        BasicValue * slot = structField(m_stack[m_sp - 1], RD16(m_pc), nullptr);
        if (!slot)
          FAIL();
        BasicValue v = *slot;     // before releasing the structure
        m_stack[m_sp - 1] = std::move(v);
        m_pc += 2;
        break;
      }

      case OP_STFIELD:
      {
        StructField const * field;
        BasicValue * slot = structField(m_stack[m_sp - 2], RD16(m_pc), &field);
        if (!slot)
          FAIL();
        if (!sameObject(m_stack[m_sp - 1], *slot)) {
          if (!convertField(m_stack[m_sp - 1], *field))
            FAIL();
          *slot = std::move(m_stack[m_sp - 1]);
        }
        m_pc += 2;
        for (int i = 0; i < 2; ++i)
          m_stack[--m_sp].clear();
        break;
      }

      case OP_MKSTRUCT:
      {
        BasicValue v = newInstance(code[m_pc++]);
        if (!v.isStruct()) {
          runtimeError("Out of memory");
          FAIL();
        }
        m_stack[m_sp++] = std::move(v);
        break;
      }

      case OP_MKDIM:
      {
        int n = code[m_pc], type = code[m_pc + 1];
        m_pc += 2;
        int sizes[4];
        for (int i = 0; i < n; ++i) {
          BasicValue & v = m_stack[m_sp - n + i];
          if (!v.isNumber()) {
            runtimeError("Array size must be a number");
            FAIL();
          }
          sizes[i] = v.toInt() + 1;
          if (sizes[i] < 1) {
            runtimeError("Invalid array size %d", sizes[i] - 1);
            FAIL();
          }
        }
        BasicValue a = newTypedArray(n, sizes, type);
        if (!a.isArray()) {
          runtimeError("Out of memory (array too big)");
          FAIL();
        }
        for (int i = 0; i < n; ++i)
          m_stack[--m_sp].clear();
        m_stack[m_sp++] = std::move(a);
        break;
      }

      case OP_MKARR:
      {
        int n = RD16(m_pc);
        m_pc += 2;
        BasicValue a = BasicValue::newArray(1, &n, false);
        if (!a.isArray()) {
          runtimeError("Out of memory");
          FAIL();
        }
        for (int i = 0; i < n; ++i) {
          BasicValue & v = m_stack[m_sp - n + i];
          if (!ownValue(v))
            FAIL();
          a.m_array->items[i] = std::move(v);
        }
        m_sp -= n;
        m_stack[m_sp++] = std::move(a);
        break;
      }

      case OP_FORTEST:
      case OP_FORNEXT:
      {
        BasicValue & v    = VAR(RD16(m_pc));
        BasicValue & lim  = VAR(RD16(m_pc + 2));
        BasicValue & step = VAR(RD16(m_pc + 4));
        uint32_t target = RD32(m_pc + 6);
        m_pc += 10;
        bool inRange;
        if (v.isInt() && lim.isInt() && step.isInt()) {
          int32_t x = v.toInt();
          if (op == OP_FORNEXT) {
            int32_t r;
            if (__builtin_add_overflow(x, step.toInt(), &r))
              break;  // end of the loop
            x = r;
            v = x;
          }
          inRange = step.toInt() >= 0 ? x <= lim.toInt() : x >= lim.toInt();
        } else if (v.isInteger() && lim.isInteger() && step.isInteger()) {
          int64_t x = v.toInt64();
          if (op == OP_FORNEXT) {
            x += step.toInt64();
            v = fromInt64(x);
          }
          inRange = step.toInt64() >= 0 ? x <= lim.toInt64() : x >= lim.toInt64();
        } else {
          if (!v.isNumber() || !lim.isNumber() || !step.isNumber()) {
            runtimeError("FOR needs numbers");
            FAIL();
          }
          float x = v.toFloat();
          if (op == OP_FORNEXT) {
            x += step.toFloat();
            v = BasicValue(x);
          }
          inRange = step.toFloat() >= 0 ? x <= lim.toFloat() : x >= lim.toFloat();
        }
        if (op == OP_FORTEST) {
          if (!inRange)
            m_pc = target;
        } else if (inRange)
          m_pc = target;
        break;
      }

      case OP_EACH:
      {
        BasicValue & arr = VAR(RD16(m_pc));
        BasicValue & idx = VAR(RD16(m_pc + 2));
        uint16_t varRef = RD16(m_pc + 4);
        bool noVar = varRef == NO_VAR;
        uint32_t end = RD32(m_pc + 6);
        m_pc += 10;
        int i = idx.toInt();
        if (arr.isArray()) {
          if (i >= arr.count()) {
            m_pc = end;
            break;
          }
          if (!noVar)
            VAR(varRef) = arr.item(i);
        } else if (arr.isString()) {
          if (i >= arr.strLength()) {
            m_pc = end;
            break;
          }
          if (!noVar)
            VAR(varRef) = BasicValue(arr.str() + i, 1);
        } else {
          runtimeError("FOREACH needs an array or a string");
          FAIL();
        }
        idx = i + 1;
        break;
      }

      case OP_LDELEM:
      {
        BasicValue & arr = VAR(RD16(m_pc));
        int i = VAR(RD16(m_pc + 2)).toInt() - 1;
        m_pc += 4;
        BasicValue v = arr.isArray() ? arr.item(i) : BasicValue(arr.str() + i, 1);
        m_stack[m_sp++] = std::move(v);
        break;
      }

      case OP_STELEM:
      {
        BasicValue & arr = VAR(RD16(m_pc));
        int idx = VAR(RD16(m_pc + 2)).toInt() - 1;
        uint32_t end = RD32(m_pc + 4);
        m_pc += 8;
        if (arr.isArray()) {
          if (!storeItem(arr, idx, m_stack[m_sp - 1]))
            FAIL();
          m_stack[--m_sp].clear();
          m_pc = end;
        }
        break;
      }

      case OP_PRINT:
        printValue(m_stack[m_sp - 1]);
        m_stack[--m_sp].clear();
        if (m_channel && !m_files[m_channel - 1])
          FAIL();
        break;

      case OP_PRINTTAB:
        if (m_channel)
          output("\t", 1);
        else {
          int n = PRINT_ZONE - m_column % PRINT_ZONE;
          output("              ", n);
        }
        break;

      case OP_PRINTNL:
        output("\n", 1);
        break;

      case OP_SETCHAN:
      {
        BasicValue & v = m_stack[m_sp - 1];
        int ch = v.toInt();
        m_stack[--m_sp].clear();
        if (ch != 0 && !channelFile(ch, false))
          FAIL();
        m_channel = ch;
        break;
      }

      case OP_INPUT:
      {
        BasicValue line;
        if (!readInputLine(line)) {
          if (m_stopRequest)
            return BasicResult::Stopped;
          FAIL();
        }
        m_stack[m_sp++] = std::move(line);
        break;
      }

      case OP_INFIELD:
      {
        int field = code[m_pc], isStr = code[m_pc + 1];
        m_pc += 2;
        BasicValue & line = m_stack[m_sp - 1];
        char const * s = line.str();
        int len = line.strLength();
        int start = 0, end = len;
        if (field != 255) {
          // field-th comma separated field
          int f = 0;
          start = -1;
          for (int i = 0, b = 0; i <= len; ++i) {
            if (i == len || s[i] == ',') {
              if (f == field) {
                start = b;
                end = i;
                break;
              }
              ++f;
              b = i + 1;
            }
          }
          if (start < 0)
            start = end = len;
        }
        while (start < end && s[start] == ' ')
          ++start;
        while (end > start && s[end - 1] == ' ')
          --end;
        BasicValue text(s + start, end - start);
        if (isStr)
          line = std::move(text);
        else {
          bool isNum;
          BasicValue n = textToNumber(text.str(), &isNum);
          if (isNum)
            line = std::move(n);
          else
            line = std::move(text);
        }
        break;
      }

      case OP_OPEN:
      {
        BasicValue & path = m_stack[m_sp - 3];
        int mode = m_stack[m_sp - 2].toInt();
        int ch   = m_stack[m_sp - 1].toInt();
        if (ch < 1 || ch > MaxFiles) {
          runtimeError("File number must be 1 to %d", MaxFiles);
          FAIL();
        }
        if (m_files[ch - 1]) {
          runtimeError("File #%d is already open", ch);
          FAIL();
        }
        char fullPath[256];
        m_host->resolvePath(path.str(), fullPath, sizeof(fullPath));
        m_files[ch - 1] = fopen(fullPath, mode == 0 ? "r" : mode == 1 ? "w" : "a");
        if (!m_files[ch - 1]) {
          runtimeError("Can't open \"%s\"", path.str());
          FAIL();
        }
        for (int i = 0; i < 3; ++i)
          m_stack[--m_sp].clear();
        break;
      }

      case OP_CLOSE:
      {
        int ch = m_stack[m_sp - 1].toInt();
        m_stack[--m_sp].clear();
        if (ch == -1)
          closeFiles();
        else if (ch >= 1 && ch <= MaxFiles && m_files[ch - 1]) {
          fclose(m_files[ch - 1]);
          m_files[ch - 1] = nullptr;
        }
        break;
      }

      case OP_READ:
        if (m_dataPos >= (int) m_data.size()) {
          runtimeError("Out of DATA");
          FAIL();
        }
        m_stack[m_sp++] = m_data[m_dataPos++];
        break;

      case OP_RESTORE:
        m_dataPos = 0;
        break;

      default:
        runtimeError("Invalid instruction");
        FAIL();
    }
  }

error:
  m_finished = true;
  closeFiles();
  return BasicResult::Error;

  #undef VAR
  #undef FAIL
}


bool FabBasic::hasFunction(char const * name)
{
  char up[32];
  int len = (int) strlen(name);
  if (len > 31)
    return false;
  upperName(up, name, len);
  int f = findFunction(up);
  return f >= 0 && m_funcs[f].defined;
}


BasicValue * FabBasic::global(char const * name)
{
  char up[32];
  int len = (int) strlen(name);
  if (len > 31 || !m_globals)
    return nullptr;
  upperName(up, name, len);
  int g = findGlobal(up);
  return g >= 0 ? &m_globals[g] : nullptr;
}


bool FabBasic::call(char const * name, BasicValue const * args, int argc, BasicValue * result)
{
  char up[32];
  int len = (int) strlen(name);
  if (len > 31 || !m_stack) {
    setError("Unknown SUB or FUNCTION %s", name);
    return false;
  }
  upperName(up, name, len);
  int f = findFunction(up);
  if (f < 0 || !m_funcs[f].defined) {
    setError("Unknown SUB or FUNCTION %s", up);
    m_errorLine = 0;
    return false;
  }
  if (argc != m_funcs[f].params) {
    setError("%s needs %d arguments", up, m_funcs[f].params);
    m_errorLine = 0;
    return false;
  }
  if (m_sp + argc + 8 > m_stackSize) {
    setError("Out of stack space");
    return false;
  }
  // save the state of the main program (call() may be used while it is suspended or from a native)
  uint32_t savedPC = m_pc;
  uint32_t savedInstr = m_instrPC;
  int savedSP = m_sp, savedFP = m_fp, savedChannel = m_channel, savedStopFP = m_stopFP;
  bool savedFinished = m_finished;
  bool stop = m_stopRequest;
  for (int i = 0; i < argc; ++i)
    m_stack[m_sp++] = args[i];
  if (!callFunction(f, argc)) {
    while (m_sp > savedSP)
      m_stack[--m_sp].clear();
    return false;
  }
  // run until the function returns (m_fp back to savedFP)
  m_stopFP   = savedFP;
  m_finished = false;
  BasicResult r = run();
  bool ended = (r == BasicResult::Finished && m_fp > savedFP);   // END inside the function
  bool ok = (r == BasicResult::Finished && !ended);
  if (ok && result && m_sp > savedSP)
    *result = m_stack[m_sp - 1];
  if (r == BasicResult::Stopped)
    setError("Stopped");
  // unwind
  while (m_sp > savedSP)
    m_stack[--m_sp].clear();
  m_fp       = savedFP;
  m_pc       = savedPC;
  m_instrPC  = savedInstr;
  m_channel  = savedChannel;
  m_stopFP   = savedStopFP;
  m_finished = ended || savedFinished;
  if (stop)
    m_stopRequest = true;
  return ok;
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// core natives


#define NATIVE(name) static bool name(FabBasic * basic, BasicValue * a, int argc, BasicValue & r, void * ctx)
#define NEED_NUMBER(i) if (!a[i].isNumber()) { basic->setError("Argument %d must be a number", (i) + 1); return false; }
#define NEED_STRING(i) if (!a[i].isString()) { basic->setError("Argument %d must be a string", (i) + 1); return false; }


struct BasicCoreNatives {

  static float f(BasicValue const & v) { return v.toFloat(); }

  static BasicValue intOrFloat(float v)
  {
    if (v >= -2147483648.0f && v < 4294967296.0f)
      return fromInt64((int64_t) v);
    return BasicValue(v);
  }

  NATIVE(ABS_)   { NEED_NUMBER(0); r = a[0].isInteger() ? fromInt64(llabs(a[0].toInt64())) : BasicValue(fabsf(f(a[0]))); return true; }
  NATIVE(SGN_)   { NEED_NUMBER(0); float v = f(a[0]); r = v > 0 ? 1 : (v < 0 ? -1 : 0); return true; }
  NATIVE(INT_)   { NEED_NUMBER(0); r = a[0].isInteger() ? a[0] : intOrFloat(floorf(f(a[0]))); return true; }
  NATIVE(FIX_)   { NEED_NUMBER(0); r = a[0].isInteger() ? a[0] : intOrFloat(truncf(f(a[0]))); return true; }
  NATIVE(CINT_)  { NEED_NUMBER(0); r = a[0].isInteger() ? a[0] : intOrFloat(roundf(f(a[0]))); return true; }
  NATIVE(ROUND_)
  {
    NEED_NUMBER(0);
    if (argc == 1) {
      r = a[0].isInteger() ? a[0] : intOrFloat(roundf(f(a[0])));
    } else {
      NEED_NUMBER(1);
      float m = powf(10.0f, (float) a[1].toInt());
      r = BasicValue(roundf(f(a[0]) * m) / m);
    }
    return true;
  }
  NATIVE(SQR_)
  {
    NEED_NUMBER(0);
    if (f(a[0]) < 0) {
      basic->setError("Square root of a negative number");
      return false;
    }
    r = BasicValue(sqrtf(f(a[0])));
    return true;
  }
  NATIVE(SIN_)   { NEED_NUMBER(0); r = BasicValue(sinf(f(a[0]))); return true; }
  NATIVE(COS_)   { NEED_NUMBER(0); r = BasicValue(cosf(f(a[0]))); return true; }
  NATIVE(TAN_)   { NEED_NUMBER(0); r = BasicValue(tanf(f(a[0]))); return true; }
  NATIVE(ATN_)   { NEED_NUMBER(0); r = BasicValue(atanf(f(a[0]))); return true; }
  NATIVE(ATAN2_) { NEED_NUMBER(0); NEED_NUMBER(1); r = BasicValue(atan2f(f(a[0]), f(a[1]))); return true; }
  NATIVE(EXP_)   { NEED_NUMBER(0); r = BasicValue(expf(f(a[0]))); return true; }
  NATIVE(LOG_)
  {
    NEED_NUMBER(0);
    if (f(a[0]) <= 0) {
      basic->setError("Logarithm of a number <= 0");
      return false;
    }
    r = BasicValue(logf(f(a[0])));
    return true;
  }
  NATIVE(LOG10_)
  {
    NEED_NUMBER(0);
    if (f(a[0]) <= 0) {
      basic->setError("Logarithm of a number <= 0");
      return false;
    }
    r = BasicValue(log10f(f(a[0])));
    return true;
  }
  NATIVE(PI_)    { r = BasicValue(3.14159265f); return true; }

  static uint32_t rnd(FabBasic * basic)
  {
    uint32_t x = basic->m_rndState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    basic->m_rndState = x;
    return x;
  }

  NATIVE(RND_)
  {
    if (argc == 0)
      r = BasicValue((rnd(basic) >> 8) / 16777216.0f);
    else {
      NEED_NUMBER(0);
      int n = a[0].toInt();
      r = n > 0 ? (int) (rnd(basic) % (uint32_t) n) : 0;
    }
    return true;
  }

  NATIVE(RANDOMIZE_)
  {
    uint32_t seed = argc ? (uint32_t) a[0].toInt() : (uint32_t) basicMicros();
    basic->m_rndState = seed ? seed : 0x12345678;
    for (int i = 0; i < 8; ++i)
      rnd(basic);
    return true;
  }

  static int compareValues(BasicValue const & x, BasicValue const & y)
  {
    if (x.isString() && y.isString())
      return strcmp(x.str(), y.str());
    if (x.isInteger() && y.isInteger())
      return x.toInt64() < y.toInt64() ? -1 : (x.toInt64() > y.toInt64() ? 1 : 0);
    if (x.isNumber() && y.isNumber())
      return x.toFloat() < y.toFloat() ? -1 : (x.toFloat() > y.toFloat() ? 1 : 0);
    return x.isNumber() ? -1 : 1;   // numbers before strings
  }

  static bool minMax(FabBasic * basic, BasicValue * a, int argc, BasicValue & r, bool isMax)
  {
    // arguments or one array
    bool isArray = argc == 1 && a[0].isArray();
    int n = isArray ? a[0].count() : argc;
    if (n == 0) {
      basic->setError("Empty array");
      return false;
    }
    for (int i = 0; i < n; ++i) {
      BasicValue v = isArray ? a[0].item(i) : a[i];
      if (!v.isNumber()) {
        basic->setError("MIN and MAX need numbers");
        return false;
      }
      if (i == 0 || (isMax ? compareValues(v, r) > 0 : compareValues(v, r) < 0))
        r = v;
    }
    return true;
  }

  NATIVE(MIN_)   { return minMax(basic, a, argc, r, false); }
  NATIVE(MAX_)   { return minMax(basic, a, argc, r, true); }

  NATIVE(CLAMP_)
  {
    NEED_NUMBER(0); NEED_NUMBER(1); NEED_NUMBER(2);
    if (a[0].toFloat() < a[1].toFloat())
      r = a[1];
    else if (a[0].toFloat() > a[2].toFloat())
      r = a[2];
    else
      r = a[0];
    return true;
  }

  NATIVE(LEN_)
  {
    if (a[0].isArray())
      r = a[0].count();
    else if (a[0].isString())
      r = a[0].strLength();
    else {
      basic->setError("LEN needs a string or an array");
      return false;
    }
    return true;
  }

  NATIVE(LEFT_)
  {
    NEED_STRING(0); NEED_NUMBER(1);
    int n = a[1].toInt(), len = a[0].strLength();
    n = n < 0 ? 0 : (n > len ? len : n);
    r = BasicValue(a[0].str(), n);
    return true;
  }

  NATIVE(RIGHT_)
  {
    NEED_STRING(0); NEED_NUMBER(1);
    int n = a[1].toInt(), len = a[0].strLength();
    n = n < 0 ? 0 : (n > len ? len : n);
    r = BasicValue(a[0].str() + len - n, n);
    return true;
  }

  NATIVE(MID_)
  {
    NEED_STRING(0); NEED_NUMBER(1);
    int len = a[0].strLength();
    int start = a[1].toInt() - 1;
    int n = argc > 2 ? a[2].toInt() : len;
    if (start < 0)
      start = 0;
    if (start > len)
      start = len;
    if (n < 0)
      n = 0;
    if (start + n > len)
      n = len - start;
    r = BasicValue(a[0].str() + start, n);
    return true;
  }

  NATIVE(INSTR_)
  {
    // INSTR(s, find) or INSTR(start, s, find)
    int start = 0;
    BasicValue * s = a;
    if (argc == 3) {
      NEED_NUMBER(0);
      start = a[0].toInt() - 1;
      s = a + 1;
    }
    if (!s[0].isString() || !s[1].isString()) {
      basic->setError("INSTR needs strings");
      return false;
    }
    if (start < 0)
      start = 0;
    if (start > s[0].strLength()) {
      r = 0;
      return true;
    }
    char const * p = strstr(s[0].str() + start, s[1].str());
    r = p ? (int) (p - s[0].str()) + 1 : 0;
    return true;
  }

  static bool mapString(FabBasic * basic, BasicValue * a, BasicValue & r, int (*fn)(int))
  {
    NEED_STRING(0);
    int len = a[0].strLength();
    r = BasicValue(a[0].str(), len);
    if (!r.isString())
      return false;
    char * d = r.strData();
    for (int i = 0; i < len; ++i)
      d[i] = fn((unsigned char) d[i]);
    return true;
  }

  NATIVE(UCASE_) { return mapString(basic, a, r, toupper); }
  NATIVE(LCASE_) { return mapString(basic, a, r, tolower); }

  static bool trim(FabBasic * basic, BasicValue * a, BasicValue & r, bool left, bool right)
  {
    NEED_STRING(0);
    char const * s = a[0].str();
    int b = 0, e = a[0].strLength();
    while (left && b < e && isspace((unsigned char) s[b]))
      ++b;
    while (right && e > b && isspace((unsigned char) s[e - 1]))
      --e;
    r = BasicValue(s + b, e - b);
    return true;
  }

  NATIVE(TRIM_)  { return trim(basic, a, r, true, true); }
  NATIVE(LTRIM_) { return trim(basic, a, r, true, false); }
  NATIVE(RTRIM_) { return trim(basic, a, r, false, true); }

  NATIVE(STR_)   { r = toText(a[0]); return true; }

  NATIVE(VAL_)   { NEED_STRING(0); r = textToNumber(a[0].str()); return true; }

  NATIVE(CHR_)
  {
    NEED_NUMBER(0);
    char c = (char) a[0].toInt();
    r = BasicValue(&c, 1);
    return true;
  }

  NATIVE(ASC_)
  {
    NEED_STRING(0);
    r = a[0].strLength() ? (int) (unsigned char) a[0].str()[0] : 0;
    return true;
  }

  static bool toBase(FabBasic * basic, BasicValue * a, int argc, BasicValue & r, int bits)
  {
    NEED_NUMBER(0);
    uint32_t v = (uint32_t) a[0].toInt();
    int digits = argc > 1 ? a[1].toInt() : 0;
    char buf[40];
    int n = 0;
    do {
      int d = v & ((1 << bits) - 1);
      buf[n++] = "0123456789ABCDEF"[d];
      v >>= bits;
    } while (v);
    while (n < digits && n < 32)
      buf[n++] = '0';
    for (int i = 0; i < n / 2; ++i) {
      char t = buf[i];
      buf[i] = buf[n - 1 - i];
      buf[n - 1 - i] = t;
    }
    r = BasicValue(buf, n);
    return true;
  }

  NATIVE(HEX_)   { return toBase(basic, a, argc, r, 4); }
  NATIVE(BIN_)   { return toBase(basic, a, argc, r, 1); }

  NATIVE(SPACE_)
  {
    NEED_NUMBER(0);
    int n = a[0].toInt();
    r = BasicValue::newString(n < 0 ? 0 : (n > 32767 ? 32767 : n));
    return true;
  }

  NATIVE(STRING_)
  {
    NEED_NUMBER(0);
    int n = a[0].toInt();
    n = n < 0 ? 0 : (n > 32767 ? 32767 : n);
    char c = a[1].isString() ? (a[1].strLength() ? a[1].str()[0] : ' ') : (char) a[1].toInt();
    r = BasicValue::newString(n);
    if (r.isString())
      memset(r.strData(), c, n);
    return true;
  }

  NATIVE(REPLACE_)
  {
    NEED_STRING(0); NEED_STRING(1); NEED_STRING(2);
    char const * s = a[0].str();
    char const * find = a[1].str();
    int flen = a[1].strLength(), rlen = a[2].strLength();
    if (flen == 0) {
      r = a[0];
      return true;
    }
    int count = 0;
    for (char const * p = strstr(s, find); p; p = strstr(p + flen, find))
      ++count;
    r = BasicValue::newString(a[0].strLength() + count * (rlen - flen));
    if (!r.isString())
      return false;
    char * d = r.strData();
    while (true) {
      char const * p = strstr(s, find);
      if (!p) {
        strcpy(d, s);
        break;
      }
      memcpy(d, s, p - s);
      d += p - s;
      memcpy(d, a[2].str(), rlen);
      d += rlen;
      s = p + flen;
    }
    return true;
  }

  NATIVE(SPLIT_)
  {
    NEED_STRING(0);
    char const * sep = argc > 1 ? a[1].str() : ",";
    int slen = (int) strlen(sep);
    char const * s = a[0].str();
    int n = 1;
    if (slen)
      for (char const * p = strstr(s, sep); p; p = strstr(p + slen, sep))
        ++n;
    r = BasicValue::newArray(1, &n, false);
    if (!r.isArray())
      return false;
    for (int i = 0; i < n; ++i) {
      char const * p = slen ? strstr(s, sep) : nullptr;
      int len = p ? (int) (p - s) : (int) strlen(s);
      r.setItem(i, BasicValue(s, len));
      s = p ? p + slen : s + len;
    }
    return true;
  }

  NATIVE(JOIN_)
  {
    if (!a[0].isArray()) {
      basic->setError("JOIN needs an array");
      return false;
    }
    char const * sep = argc > 1 ? a[1].str() : ",";
    int slen = (int) strlen(sep);
    int total = 0, n = a[0].count();
    for (int i = 0; i < n; ++i)
      total += toText(a[0].item(i)).strLength() + (i ? slen : 0);
    r = BasicValue::newString(total);
    if (!r.isString())
      return false;
    char * d = r.strData();
    for (int i = 0; i < n; ++i) {
      if (i) {
        memcpy(d, sep, slen);
        d += slen;
      }
      BasicValue t = toText(a[0].item(i));
      memcpy(d, t.str(), t.strLength());
      d += t.strLength();
    }
    return true;
  }

  NATIVE(UBOUND_)
  {
    if (!a[0].isArray()) {
      basic->setError("UBOUND needs an array");
      return false;
    }
    int dim = argc > 1 ? a[1].toInt() - 1 : 0;
    if (dim < 0 || dim >= a[0].dimensions()) {
      basic->setError("Invalid dimension");
      return false;
    }
    r = a[0].dimensionSize(dim) - 1;
    return true;
  }

  NATIVE(LBOUND_) { r = 0; return true; }

  // shell sort
  template <typename T>
  static void sortPacked(T * v, int n, bool desc)
  {
    for (int gap = n / 2; gap > 0; gap = gap == 2 ? 1 : gap * 5 / 11)
      for (int i = gap; i < n; ++i) {
        T t = v[i];
        int j = i;
        for (; j >= gap && (desc ? v[j - gap] < t : v[j - gap] > t); j -= gap)
          v[j] = v[j - gap];
        v[j] = t;
      }
  }

  NATIVE(SORT_)
  {
    if (!a[0].isArray()) {
      basic->setError("SORT needs an array");
      return false;
    }
    bool desc = argc > 1 && a[1].toInt() != 0;
    int n = a[0].count();
    auto array = a[0].m_array;
    switch (array->elemType) {
      case VT_INT:    sortPacked(array->packed<int32_t>(), n, desc);  return true;
      case VT_UINT32: sortPacked(array->packed<uint32_t>(), n, desc); return true;
      case VT_FLOAT:  sortPacked(array->packed<float>(), n, desc);    return true;
      case VT_INT16:  sortPacked(array->packed<int16_t>(), n, desc);  return true;
      case VT_UINT16: sortPacked(array->packed<uint16_t>(), n, desc); return true;
      case VT_INT8:   sortPacked(array->packed<int8_t>(), n, desc);   return true;
      case VT_UINT8:
      case VT_CHAR:   sortPacked(array->packed<uint8_t>(), n, desc);  return true;
    }
    BasicValue * v = array->items;
    for (int i = 0; i < n; ++i)
      if (!v[i].isNumber() && !v[i].isString()) {
        basic->setError("SORT needs numbers or strings");
        return false;
      }
    // insertion sort (stable, arrays are small)
    for (int i = 1; i < n; ++i) {
      if ((i & 255) == 0 && !basic->host()->poll()) {
        basic->stop();
        return false;
      }
      BasicValue t = std::move(v[i]);
      int j = i - 1;
      while (j >= 0 && (desc ? compareValues(v[j], t) < 0 : compareValues(v[j], t) > 0)) {
        v[j + 1] = std::move(v[j]);
        --j;
      }
      v[j + 1] = std::move(t);
    }
    return true;
  }

  NATIVE(TYPE_)
  {
    static char const * const T[] = { "INTEGER", "UINT32", "FLOAT", "STRING", "ARRAY" };
    if (a[0].isStruct())
      r = BasicValue(a[0].m_struct->type < (int) basic->m_types.size() ? basic->m_types[a[0].m_struct->type].name : "");
    else
      r = BasicValue(T[(int) a[0].type()]);
    return true;
  }

  NATIVE(ERROR_)
  {
    basic->setError("%s", a[0].isString() ? a[0].str() : "Error");
    return false;
  }

  static int64_t s_startTime;

  NATIVE(TIMER_)  { r = BasicValue((float) ((basicMicros() - s_startTime) / 1000) / 1000.0f); return true; }
  NATIVE(MILLIS_) { r = (int) ((basicMicros() - s_startTime) / 1000); return true; }

  NATIVE(TIME_)
  {
    time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    char buf[48];
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    r = BasicValue(buf);
    return true;
  }

  NATIVE(DATE_)
  {
    time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    char buf[48];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    r = BasicValue(buf);
    return true;
  }

  // files

  static FILE * file(FabBasic * basic, BasicValue const & v)
  {
    int n = v.toInt();
    if (n < 1 || n > FabBasic::MaxFiles || !basic->m_files[n - 1]) {
      basic->setError("File #%d is not open", n);
      return nullptr;
    }
    return basic->m_files[n - 1];
  }

  NATIVE(EOF_)
  {
    FILE * f = file(basic, a[0]);
    if (!f)
      return false;
    int c = fgetc(f);
    if (c == EOF)
      r = -1;
    else {
      ungetc(c, f);
      r = 0;
    }
    return true;
  }

  NATIVE(LOF_)
  {
    FILE * f = file(basic, a[0]);
    if (!f)
      return false;
    long pos = ftell(f);
    fseek(f, 0, SEEK_END);
    r = (int) ftell(f);
    fseek(f, pos, SEEK_SET);
    return true;
  }

  static void path(FabBasic * basic, BasicValue const & v, char * buf, int size)
  {
    basic->host()->resolvePath(v.str(), buf, size);
  }

  NATIVE(EXISTS_)
  {
    NEED_STRING(0);
    char p[256];
    path(basic, a[0], p, sizeof(p));
    FILE * f = fopen(p, "r");
    if (f)
      fclose(f);
    r = f ? -1 : 0;
    return true;
  }

  NATIVE(KILL_)
  {
    NEED_STRING(0);
    char p[256];
    path(basic, a[0], p, sizeof(p));
    if (remove(p) != 0) {
      basic->setError("Can't delete \"%s\"", a[0].str());
      return false;
    }
    return true;
  }

  NATIVE(RENAME_)
  {
    NEED_STRING(0); NEED_STRING(1);
    char p1[256], p2[256];
    path(basic, a[0], p1, sizeof(p1));
    path(basic, a[1], p2, sizeof(p2));
    if (rename(p1, p2) != 0) {
      basic->setError("Can't rename \"%s\"", a[0].str());
      return false;
    }
    return true;
  }

};


int64_t BasicCoreNatives::s_startTime = basicMicros();


void FabBasic::addCoreNatives(FabBasic * b)
{
  typedef BasicCoreNatives N;
  b->addNative("ABS",       N::ABS_,       1, 1, BasicFunction);
  b->addNative("SGN",       N::SGN_,       1, 1, BasicFunction);
  b->addNative("INT",       N::INT_,       1, 1, BasicFunction);
  b->addNative("FIX",       N::FIX_,       1, 1, BasicFunction);
  b->addNative("CINT",      N::CINT_,      1, 1, BasicFunction);
  b->addNative("ROUND",     N::ROUND_,     1, 2, BasicFunction);
  b->addNative("SQR",       N::SQR_,       1, 1, BasicFunction);
  b->addNative("SIN",       N::SIN_,       1, 1, BasicFunction);
  b->addNative("COS",       N::COS_,       1, 1, BasicFunction);
  b->addNative("TAN",       N::TAN_,       1, 1, BasicFunction);
  b->addNative("ATN",       N::ATN_,       1, 1, BasicFunction);
  b->addNative("ATAN2",     N::ATAN2_,     2, 2, BasicFunction);
  b->addNative("EXP",       N::EXP_,       1, 1, BasicFunction);
  b->addNative("LOG",       N::LOG_,       1, 1, BasicFunction);
  b->addNative("LOG10",     N::LOG10_,     1, 1, BasicFunction);
  b->addNative("PI",        N::PI_,        0, 0, BasicFunction);
  b->addNative("RND",       N::RND_,       0, 1, BasicFunction);
  b->addNative("RANDOMIZE", N::RANDOMIZE_, 0, 1, BasicStatement);
  b->addNative("MIN",       N::MIN_,       1, -1, BasicFunction);
  b->addNative("MAX",       N::MAX_,       1, -1, BasicFunction);
  b->addNative("CLAMP",     N::CLAMP_,     3, 3, BasicFunction);
  b->addNative("LEN",       N::LEN_,       1, 1, BasicFunction);
  b->addNative("LEFT",     N::LEFT_,      2, 2, BasicFunction);
  b->addNative("RIGHT",    N::RIGHT_,     2, 2, BasicFunction);
  b->addNative("MID",      N::MID_,       2, 3, BasicFunction);
  b->addNative("INSTR",     N::INSTR_,     2, 3, BasicFunction);
  b->addNative("UCASE",    N::UCASE_,     1, 1, BasicFunction);
  b->addNative("LCASE",    N::LCASE_,     1, 1, BasicFunction);
  b->addNative("TRIM",     N::TRIM_,      1, 1, BasicFunction);
  b->addNative("LTRIM",    N::LTRIM_,     1, 1, BasicFunction);
  b->addNative("RTRIM",    N::RTRIM_,     1, 1, BasicFunction);
  b->addNative("STR",      N::STR_,       1, 1, BasicFunction);
  b->addNative("VAL",       N::VAL_,       1, 1, BasicFunction);
  b->addNative("CHR",      N::CHR_,       1, 1, BasicFunction);
  b->addNative("ASC",       N::ASC_,       1, 1, BasicFunction);
  b->addNative("HEX",      N::HEX_,       1, 2, BasicFunction);
  b->addNative("BIN",      N::BIN_,       1, 2, BasicFunction);
  b->addNative("SPACE",    N::SPACE_,     1, 1, BasicFunction);
  b->addNative("STRING",   N::STRING_,    2, 2, BasicFunction);
  b->addNative("REPLACE",  N::REPLACE_,   3, 3, BasicFunction);
  b->addNative("SPLIT",     N::SPLIT_,     1, 2, BasicFunction);
  b->addNative("JOIN",     N::JOIN_,      1, 2, BasicFunction);
  b->addNative("UBOUND",    N::UBOUND_,    1, 2, BasicFunction);
  b->addNative("LBOUND",    N::LBOUND_,    1, 2, BasicFunction);
  b->addNative("SORT",      N::SORT_,      1, 2, BasicStatement);
  b->addNative("TYPENAME",     N::TYPE_,      1, 1, BasicFunction);
  b->addNative("ERROR",     N::ERROR_,     1, 1, BasicStatement);
  b->addNative("TIMER",     N::TIMER_,     0, 0, BasicFunction);
  b->addNative("MILLIS",    N::MILLIS_,    0, 0, BasicFunction);
  b->addNative("TIME",     N::TIME_,      0, 0, BasicFunction);
  b->addNative("DATE",     N::DATE_,      0, 0, BasicFunction);
  b->addNative("EOF",       N::EOF_,       1, 1, BasicFunction);
  b->addNative("LOF",       N::LOF_,       1, 1, BasicFunction);
  b->addNative("EXISTS",    N::EXISTS_,    1, 1, BasicFunction);
  b->addNative("KILL",      N::KILL_,      1, 1, BasicStatement);
  b->addNative("RENAME",    N::RENAME_,    2, 2, BasicStatement);
}



} // end of namespace
