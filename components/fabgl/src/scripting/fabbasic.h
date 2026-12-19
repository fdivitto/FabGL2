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


#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::FabBasic, the FabBASIC language (compiler and virtual machine)
 *
 * The language core does not depend on the rest of the library: commands for the display, the sound, the sprites
 * and the network are added by fabgl::BasicRuntime (basicruntime.h).
 */


#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <setjmp.h>
#include <vector>


namespace fabgl {


/** \ingroup Enumerations
 * @brief Type of a FabBASIC value
 */
enum class BasicType : uint8_t {
  Int,      /**< 32 bit signed integer */
  UInt,     /**< Integer from 2147483648 to 4294967295 (smaller ones are Int) */
  Float,    /**< 32 bit floating point */
  String,   /**< String (reference counted) */
  Array,    /**< Array of values (reference counted) */
  Struct,   /**< Structure, defined by TYPE ... END TYPE (reference counted) */
};


struct BasicString;
struct BasicArray;
struct BasicStruct;


/**
 * @brief A FabBASIC value: integer, float, string, array or structure
 *
 * Strings, arrays and structures are reference counted: copying a value shares them.
 *
 * @ingroup scripting
 */
class BasicValue {

public:

  /** @brief Creates the integer 0 */
  BasicValue() : m_type(BasicType::Int) { m_int = 0; }

  /** @brief Creates an integer */
  BasicValue(int value) : m_type(BasicType::Int) { m_int = value; }

  /** @brief Creates an integer (int32_t is long on some targets) */
  BasicValue(long value) : m_type(BasicType::Int) { m_int = (int32_t) value; }

  /** @brief Creates a float */
  BasicValue(float value) : m_type(BasicType::Float) { m_float = value; }

  /** @brief Creates a string (copied) */
  BasicValue(char const * value);

  /** @brief Creates a string from the first length characters of value (copied) */
  BasicValue(char const * value, int length);

  /** @brief Creates an unsigned integer: Int up to 2147483647, UInt above */
  static BasicValue fromUnsigned(uint32_t value);

  /** @brief Copy (strings, arrays and structures are shared) */
  BasicValue(BasicValue const & value);

  /** @brief Move */
  BasicValue(BasicValue && value) : m_type(value.m_type) { m_bits = value.m_bits; value.m_type = BasicType::Int; }

  ~BasicValue() { if (m_type >= BasicType::String) release(); }

  /** @brief Assignment (strings, arrays and structures are shared) */
  BasicValue & operator=(BasicValue const & value);

  /** @brief Move assignment */
  BasicValue & operator=(BasicValue && value);

  /** @brief Assigns an integer */
  BasicValue & operator=(int value) { clear(); m_int = value; return *this; }

  /** @brief Type of the value */
  BasicType type() const             { return m_type; }

  /** @brief True for integers and floats */
  bool isNumber() const              { return m_type <= BasicType::Float; }

  /** @brief True for integers up to 2147483647 */
  bool isInt() const                 { return m_type == BasicType::Int; }

  /** @brief True for integers of any size (Int and UInt) */
  bool isInteger() const             { return m_type <= BasicType::UInt; }

  /** @brief True for floats */
  bool isFloat() const               { return m_type == BasicType::Float; }

  /** @brief True for strings */
  bool isString() const              { return m_type == BasicType::String; }

  /** @brief True for arrays */
  bool isArray() const               { return m_type == BasicType::Array; }

  /** @brief True for structures */
  bool isStruct() const              { return m_type == BasicType::Struct; }

  /** @brief The value as integer (floats are truncated, UInt gives the same 32 bits, the other types give 0) */
  int toInt() const;

  /** @brief The value as 64 bit integer (floats are truncated, the other types give 0) */
  int64_t toInt64() const;

  /** @brief The value as float (strings and arrays give 0) */
  float toFloat() const;

  /** @brief The characters of a string value ("" for the other types). Zero terminated */
  char const * str() const;

  /** @brief The length of a string value (0 for the other types) */
  int strLength() const;

  /** @brief Writes the value as text (numbers with up to 7 significant digits). Returns the length */
  int format(char * buffer, int size) const;

  /** @brief Number of elements of an array value (0 for the other types) */
  int count() const;

  /** @brief Element of an array value, by position in the whole array (0 up to count() - 1). No bounds check */
  BasicValue item(int index) const;

  /**
   * @brief Changes an element of an array value, by position in the whole array. No bounds check
   *
   * Arrays with a declared type (dim a[10] as uint8) store the value in that type.
   */
  void setItem(int index, BasicValue const & value);

  /** @brief Number of dimensions of an array value */
  int dimensions() const;

  /** @brief Number of elements of dimension dim of an array value (upper bound + 1) */
  int dimensionSize(int dim) const;

  /**
   * @brief Creates an array value
   *
   * @param dimensions Number of dimensions (1 up to 4)
   * @param sizes Number of elements of each dimension
   * @param emptyStrings If true the elements are empty strings, otherwise integers 0
   *
   * @return The array, or an integer 0 when there is not enough memory
   */
  static BasicValue newArray(int dimensions, int const * sizes, bool emptyStrings = false);

  /** @brief Creates a string of length characters (to be filled through strData()) */
  static BasicValue newString(int length);

  /** @brief Writable characters of a string created with newString() */
  char * strData();

  /** @brief Sets the value to the integer 0, releasing strings and arrays */
  void clear() { if (m_type >= BasicType::String) release(); m_type = BasicType::Int; }

private:

  friend class FabBasic;
  friend struct BasicCoreNatives;

  void release();

  BasicType m_type;
  union {
    intptr_t      m_bits;     // the whole union (pointer size)
    int32_t       m_int;
    uint32_t      m_uint;
    float         m_float;
    BasicString * m_string;
    BasicArray *  m_array;
    BasicStruct * m_struct;
  };
};


class FabBasic;


/**
 * @brief Function of a native command or function added with FabBasic::addNative()
 *
 * @param basic The interpreter
 * @param args The arguments
 * @param argc Number of arguments
 * @param result Where to put the result (functions). It is the integer 0 on entry
 * @param context The context given to FabBasic::addNative()
 *
 * @return False on error, after calling FabBasic::setError()
 */
typedef bool (*BasicNativeFunc)(FabBasic * basic, BasicValue * args, int argc, BasicValue & result, void * context);


/** @brief Flags of a native added with FabBasic::addNative() */
enum BasicNativeFlags : uint8_t {
  BasicFunction  = 1,  /**< Usable in expressions: X = NAME(arguments) */
  BasicStatement = 2,  /**< Usable as statement: NAME arguments */
  BasicBoth      = 3,  /**< Both */
  BasicUsesScreen = 4, /**< Draws on the screen or reads the keyboard (see FabBasic::usedNativeFlags()) */
  BasicUsesGraphics = 8, /**< Needs the graphic screen: not allowed after GRAPHICS OFF (see FabBasic::graphicsOff()) */
};


/** \ingroup Enumerations
 * @brief Result of FabBasic::run()
 */
enum class BasicResult {
  Finished,   /**< The program has ended (END or last statement) */
  Running,    /**< The steps given to run() are done: call run() again to continue */
  Stopped,    /**< Stopped by FabBasic::stop() or by BasicHost::poll() */
  Error,      /**< Runtime error: see FabBasic::errorMessage() and FabBasic::errorLine() */
};


/** @brief Classes of the characters given by FabBasic::highlight() (same order of uiCodeEditorStyle::colors) */
enum BasicHighlight : uint8_t {
  BasicHL_Text,       /**< Identifiers and spaces */
  BasicHL_Keyword,    /**< Keywords (IF, FOR, SUB...) */
  BasicHL_Builtin,    /**< Native commands and functions (PRINT, CIRCLE, LEN...) */
  BasicHL_Number,     /**< Numbers */
  BasicHL_String,     /**< Strings */
  BasicHL_Comment,    /**< Comments */
  BasicHL_Operator,   /**< Operators and punctuation */
};


/**
 * @brief Connects the interpreter to the console and to the files
 *
 * The default implementation writes to stdout and reads from stdin. fabgl::BasicRuntime implements it on the screen
 * and the keyboard.
 *
 * @ingroup scripting
 */
class BasicHost {
public:
  virtual ~BasicHost() { }

  /** @brief Writes text to the console (print) */
  virtual void write(char const * text, int length);

  /**
   * @brief Reads a line from the console (input, line input)
   *
   * @param buffer Where to put the line (zero terminated, without line end)
   * @param size Size of buffer
   *
   * @return False when the program has to stop
   */
  virtual bool readLine(char * buffer, int size);

  /**
   * @brief Called about every 1000 instructions (and inside the waits of the natives that call it)
   *
   * @return False to stop the program
   */
  virtual bool poll() { return true; }

  /**
   * @brief Converts a path given by the program into a file system path (open, kill...)
   *
   * The default implementation copies it.
   */
  virtual void resolvePath(char const * path, char * buffer, int size);
};


/**
 * @brief The FabBASIC interpreter
 *
 * FabBASIC is a structured BASIC without line numbers: sub and function with parameters and local variables,
 * if/elseif/else, for, foreach (also for each), while, do/loop, repeat/until, select case, exit and continue, dynamic
 * types (integers, floats, strings, arrays), declared types, structures (type ... end type), string interpolation
 * ("Hello {name}"). The program is compiled to a compact bytecode run by a virtual machine: the user code never uses
 * the C stack, so deep recursion only uses the value stack and run() can execute a program a piece at a time.
 *
 * The core includes math, string, array, file (stdio) and time functions. The application adds its own commands
 * and functions with addNative(), and can call the subs and functions of the program with call(): FabBASIC can be
 * used as the scripting language of an application. fabgl::BasicRuntime adds graphics, sound, sprites, keyboard,
 * mouse and network commands.
 *
 * See @ref guide_basic for the language reference.
 *
 * Example:
 *
 *     fabgl::FabBasic basic;
 *     if (basic.compile("for i = 1 to 3\n  print \"Hello\"; i\nnext\n"))
 *       basic.run();
 *     else
 *       printf("Line %d: %s\n", basic.errorLine(), basic.errorMessage());
 *
 * @ingroup scripting
 */
class FabBasic {

public:

  FabBasic();
  ~FabBasic();

  /**
   * @brief Sets the console and file system interface
   *
   * @param host The host (not owned), nullptr = the default one (stdout/stdin)
   */
  void setHost(BasicHost * host);

  /** @brief The current host */
  BasicHost * host()                    { return m_host; }

  /**
   * @brief Adds a native command or function
   *
   * Natives must be added before compile(). A native with the name of a core one replaces it.
   *
   * @param name Name (case insensitive, letters, digits and underscores, at most 15 characters)
   * @param func The function
   * @param minArgs Minimum number of arguments
   * @param maxArgs Maximum number of arguments (-1 = any)
   * @param flags BasicFunction, BasicStatement or BasicBoth
   * @param context Passed to func
   *
   * @return False when the table is full
   */
  bool addNative(char const * name, BasicNativeFunc func, int minArgs, int maxArgs, uint8_t flags, void * context = nullptr);

  /**
   * @brief Compiles a program, ready to run from the start
   *
   * @param source The program text (lines separated by LF or CR LF)
   *
   * @return False on error: see errorMessage(), errorLine() and errorColumn()
   */
  bool compile(char const * source);

  /**
   * @brief Runs the program
   *
   * @param maxSteps Maximum number of instructions to execute (0 = until the end)
   *
   * @return Finished, Running (maxSteps executed: call run() again), Stopped or Error
   */
  BasicResult run(int maxSteps = 0);

  /**
   * @brief Compiles one or more statements and prepares them to run (immediate mode)
   *
   * The statements are added to the compiled program (or to an empty one when there is none): they can use its
   * global variables, const and sub/function, and the variables they create remain for the next calls. They can't
   * define sub or function. Run them with run(), like a program: the program itself doesn't run again. The code of
   * the previous call is removed.
   *
   * @param statements The statements (one line, ":" separates them; more lines are allowed)
   *
   * @return False on error: see errorMessage() and errorColumn()
   */
  bool execute(char const * statements);

  /**
   * @brief Flags (BasicNativeFlags) of the natives used by the last compile() or execute(), or-ed together
   *
   * BasicUsesScreen tells whether the code draws or reads the keyboard (input and line input from the console count).
   */
  uint8_t usedNativeFlags()             { return m_usedNativeFlags; }

  /**
   * @brief True when the program compiled by compile() contains the graphics off directive
   *
   * Such a program doesn't use the graphic screen: the natives with the BasicUsesGraphics flag are compile errors.
   * The host may then send its text somewhere else (the FabBASIC IDE runs it in the Immediate pane).
   */
  bool graphicsOff()                    { return m_graphicsOff; }

  /** @brief Restarts the compiled program from the beginning (variables cleared, files closed) */
  void restart();

  /** @brief Asks the running program to stop (can be called from another task or from a native) */
  void stop()                           { m_stopRequest = true; }

  /** @brief True when stop() has been called during the current run() */
  bool stopRequested()                  { return m_stopRequest; }

  /**
   * @brief Calls a sub or function of the compiled program
   *
   * Can be called before run(), after it and from natives. The main program does not need to run first, but the
   * global variables are initialized only by the main program.
   * The values of the ref parameters are not given back: only the result and what changes in the arrays and structures.
   *
   * @param name Name of the sub or function
   * @param args Arguments
   * @param argc Number of arguments (must match the parameters)
   * @param result Optional return value
   *
   * @return False on error (errorMessage())
   */
  bool call(char const * name, BasicValue const * args = nullptr, int argc = 0, BasicValue * result = nullptr);

  /** @brief True when the program has a sub or function with this name */
  bool hasFunction(char const * name);

  /**
   * @brief Gets a global variable
   *
   * @param name Variable name
   *
   * @return The variable (writable), nullptr if the program doesn't have it
   */
  BasicValue * global(char const * name);

  /**
   * @brief Gets a field of a structure
   *
   * @param value A structure value
   * @param name Name of the field
   *
   * @return The field (writable, with a value of its declared type), nullptr if value is not a structure or
   *         doesn't have it
   */
  BasicValue * field(BasicValue const & value, char const * name);

  /**
   * @brief Creates a structure of a type defined by the program (type name)
   *
   * @param typeName Name of the type
   *
   * @return The structure, or an integer 0 when the type doesn't exist or there is not enough memory
   */
  BasicValue newStruct(char const * typeName);

  /** @brief Error message of the last compile(), run() or call() */
  char const * errorMessage()           { return m_errorMsg; }

  /** @brief Line (1 = first) of the last error, 0 if not related to a line */
  int errorLine()                       { return m_errorLine; }

  /** @brief Column (1 = first) of the last compile error */
  int errorColumn()                     { return m_errorCol; }

  /** @brief Sets a runtime error message (for natives returning false) */
  void setError(char const * format, ...);

  /** @brief Source line of the instruction being executed (for natives) */
  int currentLine();

  /**
   * @brief Classifies the characters of a source line for syntax coloring
   *
   * @param line The line
   * @param length Number of characters
   * @param classes Receives length values of BasicHighlight
   */
  void highlight(char const * line, int length, uint8_t * classes);

  /** @brief Sets the maximum number of values of the stack (default 1024, before compile()) */
  void setStackSize(int values)         { m_stackSize = values; }

  /** @brief Sets the maximum depth of sub/function calls (default 256) */
  void setMaxCallDepth(int value)       { m_maxFrames = value; }

  /** @brief Closes every file opened by the program */
  void closeFiles();

  /** @brief Size of the compiled program in bytes */
  int codeSize()                        { return (int) m_code.size(); }

  /** @brief Number of files that can be open at the same time (#1 up to #MaxFiles) */
  static constexpr int MaxFiles = 8;


  // used by the implementation

  struct Native {
    char            name[16];
    BasicNativeFunc func;
    void *          context;
    int8_t          minArgs;
    int8_t          maxArgs;
    uint8_t         flags;
  };

  struct Function {
    char                 name[32];
    uint32_t             entry;
    uint8_t              params;
    uint32_t             refParams;    // bit i = parameter i is REF
    uint8_t              retType;      // declared type of the result (VarType)
    bool                 isFunction;
    bool                 defined;
    std::vector<uint8_t> localTypes;   // declared type (VarType) per local (params included)
  };

  struct Symbol {
    char    name[32];
    uint8_t isConst;
    uint8_t type;       // declared type (VarType)
    uint8_t hasValue;   // constant with a known integer value (array sizes of type)
    int32_t value;
  };

  struct Name {
    char    text[32];
  };

  struct StructField {
    char     name[32];  // as written in the program
    uint16_t nameId;    // index in m_fieldNames
    uint8_t  type;      // declared type (VarType), of the elements for arrays
    uint8_t  dims;      // dimensions of an array field, 0 = single value
    int32_t  sizes[4];  // elements of each dimension
  };

  struct StructType {
    char                     name[32];  // as written in the program
    bool                     defined;
    std::vector<StructField> fields;
  };

  // type of a path (variable, element or field) known when compiling
  struct PathType {
    int type;           // VarType, VT_ANY = unknown
    int dims;           // array with elements of that type, 0 = single value
  };

  struct Frame {
    uint32_t retPC;
    int      bp;
    int      func;
  };

  struct Token;
  struct Loop;
  struct Fixup;
  struct LValue;
  struct Alias;

private:

  // compiler
  void clearProgram();
  bool tokenize(char const * source);
  bool lexRange(char const * source, char const * p, char const * end, int & line, char const * & lineStart);
  bool lexError(char const * message, int line, int col);
  bool lexString(char const * source, char const * body, char const * bodyEnd, int line, char const * lineStart);
  bool compilePass(int pass);
  [[noreturn]] void compileError(char const * format, ...);
  Token & tok();
  Token & peekTok(int offset = 1);
  void next();
  bool isOp(int op, int offset = 0);
  bool isKw(int kw, int offset = 0);
  bool acceptOp(int op);
  bool acceptKw(int kw);
  void expectOp(int op, char const * what);
  void expectKw(int kw, char const * what);
  bool isStatementEnd();
  void endOfStatement();
  void skipNewLines();
  bool isBlockEnd();
  int  matchingParen(int pos);
  int  pathEnd(int pos);
  bool isTypeWord(int offset = 0);
  void tokName(Token const & t, char * name);
  void parseBlock();
  void statement();
  void stIdentifier();
  bool stGraphics();
  bool stType();
  int  parseSize();
  bool typeContains(int type, int other, int depth);
  void useNative(char const * name, uint8_t flags);
  void stIf();
  void stFor();
  int  forVariable(char const * name);
  void stWhile();
  void stDo();
  void stRepeat();
  void stSelect();
  void stExit(bool isContinue);
  void stSub(bool isFunction);
  void stReturn();
  void stDim(bool local);
  void stConst();
  void stPrint();
  void stInput(bool lineInput);
  void stOpen();
  void stClose();
  void stData();
  void stRead();
  void stSwap();
  void callStatement(char const * name);
  int  parseArgs(bool parens, int func = -1);
  void argument(int func, int index);
  void emitCall(int func, int argc, int firstRef);
  void parseRefSource(LValue & lv, char const * what);
  void freezeLValue(LValue & lv);
  int  emitIndexes(LValue & lv, int index);
  bool acceptRef();
  Alias * findAlias(char const * name);
  Alias * findAlias(int ref);
  void checkNotAlias(char const * name);
  void emitStoreAlias(Alias const & alias);
  void emitAliasIndex(Alias const & alias);
  void emitStoreIndexed(int ref, int n);
  void parseLValue(LValue & lv);
  void emitLValuePrefix(LValue & lv);
  void emitLValueLoad(LValue & lv);
  void emitLValueStore(LValue & lv);
  void emitLValueSteps(LValue & lv, int count);
  int  parseIndexes();
  int  parseFieldName(PathType & path);
  void indexedPath(PathType & path, int n);
  void postfix(PathType path, bool paren);
  void expr();
  void exprOr();
  void exprAnd();
  void exprNot();
  void exprCompare();
  void exprConcat();
  void exprAdd();
  void exprMul();
  void exprUnary();
  void exprPower();
  void exprPrimary();
  void identifierExpr();
  int  findLocal(char const * name);
  int  findGlobal(char const * name);
  int  findFunction(char const * name);
  int  findNative(char const * name);
  int  addLocal(char const * name, bool isConst = false, int type = 0);
  int  addGlobal(char const * name, bool isConst = false);
  int  findType(char const * name);
  int  findFieldName(char const * name);
  void typeName(int type, char * name);
  int  parseTypeName();
  Symbol & symbol(int ref);
  void declareType(int ref, int type, char const * name);
  void emitDefault(int type);
  int  newTemp();
  int  resolveVar(char const * name, bool create, bool * isConst = nullptr);
  void emitLoadVar(int ref);
  void emitStoreVar(int ref);
  void emitLoadRaw(int ref);
  void emitStoreRaw(int ref);
  void emit8(uint8_t v)                 { m_code.push_back(v); }
  void emit16(uint16_t v);
  void emit32(uint32_t v);
  int  emitJump(uint8_t op);
  void patchJump(int pos, int target);
  void patch32(int pos, uint32_t value);
  int  pc()                             { return (int) m_code.size(); }
  void markLine();
  void pushLoop(int kind);
  void popLoop(int continueTarget, int breakTarget);
  int  addString(char const * text, int length);
  void emitString(char const * text, int length);
  void emitInt(int32_t value);
  void decodeString(Token const & t, char * buffer, int size);

  // virtual machine
  bool startFrames();
  bool runtimeError(char const * format, ...);
  bool convertValue(BasicValue & value, int type);
  BasicValue defaultValue(int type);
  BasicValue newInstance(int type);
  BasicValue newTypedArray(int dimensions, int const * sizes, int type);
  bool copyValue(BasicValue & value, int depth = 0);
  bool ownValue(BasicValue & value);
  bool convertField(BasicValue & value, StructField const & field);
  BasicValue * structField(BasicValue const & value, int nameId, StructField const * * field);
  bool loadIndexed(BasicValue & value, BasicValue * idx, int n);
  bool storeIndexed(BasicValue & slot, BasicValue * idx, int n, BasicValue & value);
  bool storeItem(BasicValue & array, int pos, BasicValue & value);
  static bool sameObject(BasicValue const & a, BasicValue const & b);
  bool storeChar(BasicValue & slot, BasicValue const & index, BasicValue const & value);
  bool opArith(int op);
  bool opCompare(int op);
  static bool sameStruct(BasicValue const & a, BasicValue const & b, int depth);
  bool callFunction(int func, int argc);
  bool callNative(int native, int argc);
  bool doReturn();
  bool arrayPosition(BasicValue const & array, BasicValue * idx, int * pos);
  bool printValue(BasicValue const & value);
  void output(char const * text, int length);
  bool readInputLine(BasicValue & result);
  FILE * channelFile(int n, bool forWrite);
  int  lineOfPC(uint32_t pc);

  static void addCoreNatives(FabBasic * basic);

  // compiler state
  char const *         m_source;
  std::vector<Token>   m_tokens;
  int                  m_tokPos;
  int                  m_pass;
  jmp_buf              m_jmp;
  int                  m_curFunc;     // -1 = main program
  std::vector<Symbol>  m_locals;      // of m_curFunc
  std::vector<Loop>    m_loops;
  std::vector<Fixup>   m_fixups;
  std::vector<Alias>   m_aliases;     // variables of the open "foreach ref" loops
  std::vector<LValue>  m_refArgs;     // arguments of the REF parameters of the calls being compiled

  // program
  std::vector<uint8_t>    m_code;
  std::vector<uint32_t>   m_lines;    // pairs: pc, line
  std::vector<BasicValue> m_strings;
  std::vector<BasicValue> m_data;
  std::vector<Symbol>     m_globalNames;
  std::vector<StructType> m_types;           // type ... end type
  std::vector<Name>       m_fieldNames;      // names of the fields of every type (upper case)
  std::vector<Function>   m_funcs;
  std::vector<Native>     m_natives;
  int                     m_coreNatives;
  uint8_t                 m_usedNativeFlags;
  bool                    m_immediate;       // compiling execute() statements
  bool                    m_graphicsOff;     // the program contains graphics off
  uint32_t                m_programCodeSize; // code, lines, strings and data of the program (execute() adds after)
  uint32_t                m_programLines;
  uint32_t                m_programStrings;
  uint32_t                m_programData;

  // runtime
  BasicHost *          m_host;
  BasicValue *         m_globals;
  int                  m_globalsCount;
  BasicValue *         m_stack;
  int                  m_stackSize;
  int                  m_sp;
  Frame *              m_frames;
  int                  m_maxFrames;
  int                  m_fp;          // number of active frames
  uint32_t             m_pc;
  uint32_t             m_instrPC;     // pc of the current instruction
  bool                 m_finished;
  volatile bool        m_stopRequest;
  int                  m_channel;     // print/INPUT channel, 0 = console
  int                  m_column;      // console column (print ,)
  int                  m_dataPos;
  FILE *               m_files[MaxFiles];
  uint32_t             m_rndState;
  int                  m_stopFP;      // call(): frame depth where run() returns
  BasicValue           m_empty;       // shared empty string

  // errors
  char                 m_errorMsg[96];
  int                  m_errorLine;
  int                  m_errorCol;

  friend struct BasicCoreNatives;
};


} // end of namespace
