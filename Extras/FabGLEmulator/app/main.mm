// FabGL Emulator - the app.
//
// Launcher: lists the apps (README text and screenshot) and runs the selected one.
// Board session: the app runs as a separate process (Contents/MacOS/boards/<Name>) linked to the app through
// a shared memory object (common/emulink.h). The app is its VGA monitor, speaker, PS/2 keyboard and mouse and the
// serial console (stdin/stdout of the process). Exit code 3 = esp_restart(): the board is started again.

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <AudioToolbox/AudioToolbox.h>
#import <Carbon/Carbon.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>

#include <vector>

#include "emulink.h"


static NSString * const kSDFolderKey    = @"SDFolder";
static NSString * const kLastExampleKey = @"LastExample";
static NSString * const kSharpPixelsKey = @"SharpPixels";


///////////////////////////////////////////////////////////////////////////////////////////////////
// apps

@interface Example : NSObject
@property (copy) NSString * name;
@property (copy) NSString * category;
@property (copy) NSString * title;
@property (copy) NSString * summary;
@property (copy) NSString * readme;
@property (copy) NSString * screenshotPath;
@property (copy) NSString * boardPath;
@property BOOL console;      // driven from the serial console: open it when the app starts
@end

@implementation Example
@end


static NSString * resourcesExamplesFolder()
{
  return [[NSBundle mainBundle].resourcePath stringByAppendingPathComponent:@"apps"];
}


// app categories (folders under apps/) in display order, with the launcher headers; unknown categories go last
static NSArray<NSString *> * appCategories()
{
  return @[ @"Emulators", @"Games", @"Music", @"InputOutput", @"LibraryFeatures", @"Developing" ];
}


static NSString * categoryTitle(NSString * category)
{
  NSDictionary * titles = @{ @"Emulators" : @"EMULATORS", @"Games" : @"GAMES", @"Music" : @"MUSIC",
                             @"InputOutput" : @"INPUT / OUTPUT", @"LibraryFeatures" : @"LIBRARY FEATURES",
                             @"Developing" : @"DEVELOPING" };
  return titles[category] ?: category.uppercaseString;
}


// app folders: apps/<Category>/<Name> (also deeper, e.g. apps/Emulators/VIC20/PS2VGA), those with a README.md
static NSArray<Example *> * loadExamples()
{
  NSMutableArray * list = [NSMutableArray array];
  NSFileManager * fm = [NSFileManager defaultManager];
  NSString * boards = [[NSBundle mainBundle].executablePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"boards"];
  NSArray * found = [[fm contentsOfDirectoryAtPath:resourcesExamplesFolder() error:nil] sortedArrayUsingSelector:@selector(caseInsensitiveCompare:)];
  NSMutableArray * categories = [appCategories() mutableCopy];
  for (NSString * c in found)
    if (![categories containsObject:c])
      [categories addObject:c];
  for (NSString * category in categories) {
    NSString * catFolder = [resourcesExamplesFolder() stringByAppendingPathComponent:category];
    NSMutableArray * names = [NSMutableArray array];
    for (NSString * rel in [fm subpathsOfDirectoryAtPath:catFolder error:nil])
      if ([rel.lastPathComponent isEqualToString:@"README.md"] && rel.pathComponents.count > 1)   // not a category README
        [names addObject:rel.stringByDeletingLastPathComponent];
    [names sortUsingSelector:@selector(caseInsensitiveCompare:)];
    for (NSString * path in names) {
      NSString * name  = path.lastPathComponent;
      NSString * board = [boards stringByAppendingPathComponent:name];
      if (![fm isExecutableFileAtPath:board])
        continue;
      Example * e = [Example new];
      e.name      = name;
      e.category  = category;
      e.boardPath = board;
      NSString * folder = [catFolder stringByAppendingPathComponent:path];
      e.console   = [fm fileExistsAtPath:[folder stringByAppendingPathComponent:@"console"]];
      NSString * readme = [NSString stringWithContentsOfFile:[folder stringByAppendingPathComponent:@"README.md"] encoding:NSUTF8StringEncoding error:nil] ?: @"";
      e.readme = readme;
      e.title  = name;
      // summary: first paragraph after the title
      NSMutableString * summary = [NSMutableString string];
      BOOL afterTitle = NO;
      for (NSString * line in [readme componentsSeparatedByString:@"\n"]) {
        NSString * t = [line stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        if ([t hasPrefix:@"# "]) {
          afterTitle = YES;
          continue;
        }
        if (!afterTitle)
          continue;
        if (t.length == 0) {
          if (summary.length)
            break;
          continue;
        }
        if ([t hasPrefix:@"#"] || [t hasPrefix:@"|"])
          break;
        if (summary.length)
          [summary appendString:@" "];
        [summary appendString:t];
      }
      e.summary = summary;
      NSString * shots = [folder stringByAppendingPathComponent:@"screenshots"];
      NSArray * images = [[fm contentsOfDirectoryAtPath:shots error:nil] sortedArrayUsingSelector:@selector(compare:)];
      for (NSString * img in images)
        if ([img.pathExtension.lowercaseString isEqualToString:@"webp"] || [img.pathExtension.lowercaseString isEqualToString:@"png"]) {
          e.screenshotPath = [shots stringByAppendingPathComponent:img];
          break;
        }
      [list addObject:e];
    }
  }
  return list;
}


// README markdown -> attributed text (headings, bullets, inline styles). The Screenshots section is left out.
static NSAttributedString * renderReadme(NSString * markdown)
{
  NSMutableAttributedString * out = [NSMutableAttributedString new];
  NSFont * body = [NSFont systemFontOfSize:13];
  NSFont * mono = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightRegular];
  NSColor * text = [NSColor labelColor];
  BOOL skip = NO, inCode = NO, first = YES;
  for (NSString * rawLine in [markdown componentsSeparatedByString:@"\n"]) {
    NSString * line = [rawLine stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@"\r"]];
    if ([line hasPrefix:@"```"]) {
      inCode = !inCode;
      continue;
    }
    if (!inCode && [line hasPrefix:@"#"]) {
      skip = [line hasPrefix:@"## Screenshots"];
      if (skip)
        continue;
      NSUInteger level = 0;
      while (level < line.length && [line characterAtIndex:level] == '#')
        ++level;
      if (level == 1)
        continue;   // the title is shown above the screenshot
      NSString * title = [[line substringFromIndex:level] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
      CGFloat size = level == 1 ? 22 : level == 2 ? 16 : 14;
      NSMutableParagraphStyle * ps = [NSMutableParagraphStyle new];
      ps.paragraphSpacingBefore = first ? 0 : (level == 1 ? 4 : 10);
      ps.paragraphSpacing = 4;
      [out appendAttributedString:[[NSAttributedString alloc] initWithString:[title stringByAppendingString:@"\n"]
        attributes:@{ NSFontAttributeName: [NSFont systemFontOfSize:size weight:NSFontWeightSemibold], NSForegroundColorAttributeName: text, NSParagraphStyleAttributeName: ps }]];
      first = NO;
      continue;
    }
    if (skip)
      continue;
    if (inCode) {
      [out appendAttributedString:[[NSAttributedString alloc] initWithString:[line stringByAppendingString:@"\n"]
        attributes:@{ NSFontAttributeName: mono, NSForegroundColorAttributeName: [NSColor secondaryLabelColor] }]];
      continue;
    }
    NSString * content = line;
    NSString * prefix = @"";
    NSString * trimmed = [line stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
    if ([trimmed hasPrefix:@"|"]) {
      // table row: separator rows are dropped, cells are separated by spaces
      if ([trimmed stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@"|-: "]].length == 0)
        continue;
      NSMutableArray * cells = [NSMutableArray array];
      for (NSString * c in [trimmed componentsSeparatedByString:@"|"]) {
        NSString * t = [c stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        if (t.length)
          [cells addObject:t];
      }
      prefix  = @"  ";
      content = [cells componentsJoinedByString:@"  —  "];
    }
    if ([trimmed hasPrefix:@"- "] || [trimmed hasPrefix:@"* "]) {
      NSUInteger indent = [line rangeOfString:trimmed].location;
      prefix = [[@"" stringByPaddingToLength:indent withString:@" " startingAtIndex:0] stringByAppendingString:@"  •  "];
      content = [trimmed substringFromIndex:2];
    }
    NSAttributedString * inl = [[NSAttributedString alloc] initWithMarkdownString:content
      options:[[NSAttributedStringMarkdownParsingOptions alloc] init] baseURL:nil error:nil];
    NSMutableAttributedString * para = [[NSMutableAttributedString alloc] initWithString:prefix attributes:@{ NSFontAttributeName: body, NSForegroundColorAttributeName: text }];
    if (inl) {
      NSMutableAttributedString * m = [inl mutableCopy];
      [m enumerateAttributesInRange:NSMakeRange(0, m.length) options:0 usingBlock:^(NSDictionary * attrs, NSRange range, BOOL *) {
        NSFont * f = body;
        NSInlinePresentationIntent intent = (NSInlinePresentationIntent) [attrs[NSInlinePresentationIntentAttributeName] unsignedIntegerValue];
        if (intent & NSInlinePresentationIntentCode)
          f = mono;
        else if (intent & NSInlinePresentationIntentStronglyEmphasized)
          f = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
        [m addAttribute:NSFontAttributeName value:f range:range];
        [m addAttribute:NSForegroundColorAttributeName value:attrs[NSLinkAttributeName] ? [NSColor linkColor] : text range:range];
      }];
      [para appendAttributedString:m];
    } else
      [para appendAttributedString:[[NSAttributedString alloc] initWithString:content attributes:@{ NSFontAttributeName: body, NSForegroundColorAttributeName: text }]];
    [para appendAttributedString:[[NSAttributedString alloc] initWithString:@"\n" attributes:@{ NSFontAttributeName: body }]];
    [out appendAttributedString:para];
  }
  return out;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// PS/2 keyboard: macOS key codes -> PS/2 set 2

static uint16_t ps2Code(unsigned short keyCode, BOOL iso)
{
  // ISO keyboards: the key at the left of "1" and the key at the right of the left shift are swapped
  if (iso && keyCode == kVK_ISO_Section) return 0x0E;
  if (iso && keyCode == kVK_ANSI_Grave)  return 0x61;
  switch (keyCode) {
    case kVK_ANSI_A: return 0x1C;  case kVK_ANSI_B: return 0x32;  case kVK_ANSI_C: return 0x21;  case kVK_ANSI_D: return 0x23;
    case kVK_ANSI_E: return 0x24;  case kVK_ANSI_F: return 0x2B;  case kVK_ANSI_G: return 0x34;  case kVK_ANSI_H: return 0x33;
    case kVK_ANSI_I: return 0x43;  case kVK_ANSI_J: return 0x3B;  case kVK_ANSI_K: return 0x42;  case kVK_ANSI_L: return 0x4B;
    case kVK_ANSI_M: return 0x3A;  case kVK_ANSI_N: return 0x31;  case kVK_ANSI_O: return 0x44;  case kVK_ANSI_P: return 0x4D;
    case kVK_ANSI_Q: return 0x15;  case kVK_ANSI_R: return 0x2D;  case kVK_ANSI_S: return 0x1B;  case kVK_ANSI_T: return 0x2C;
    case kVK_ANSI_U: return 0x3C;  case kVK_ANSI_V: return 0x2A;  case kVK_ANSI_W: return 0x1D;  case kVK_ANSI_X: return 0x22;
    case kVK_ANSI_Y: return 0x35;  case kVK_ANSI_Z: return 0x1A;
    case kVK_ANSI_1: return 0x16;  case kVK_ANSI_2: return 0x1E;  case kVK_ANSI_3: return 0x26;  case kVK_ANSI_4: return 0x25;
    case kVK_ANSI_5: return 0x2E;  case kVK_ANSI_6: return 0x36;  case kVK_ANSI_7: return 0x3D;  case kVK_ANSI_8: return 0x3E;
    case kVK_ANSI_9: return 0x46;  case kVK_ANSI_0: return 0x45;
    case kVK_ANSI_Grave:        return 0x0E;
    case kVK_ISO_Section:       return 0x61;
    case kVK_ANSI_Minus:        return 0x4E;
    case kVK_ANSI_Equal:        return 0x55;
    case kVK_ANSI_LeftBracket:  return 0x54;
    case kVK_ANSI_RightBracket: return 0x5B;
    case kVK_ANSI_Backslash:    return 0x5D;
    case kVK_ANSI_Semicolon:    return 0x4C;
    case kVK_ANSI_Quote:        return 0x52;
    case kVK_ANSI_Comma:        return 0x41;
    case kVK_ANSI_Period:       return 0x49;
    case kVK_ANSI_Slash:        return 0x4A;
    case kVK_Return:            return 0x5A;
    case kVK_Tab:               return 0x0D;
    case kVK_Space:             return 0x29;
    case kVK_Delete:            return 0x66;    // backspace
    case kVK_Escape:            return 0x76;
    case kVK_Shift:             return 0x12;
    case kVK_RightShift:        return 0x59;
    case kVK_Control:           return 0x14;
    case kVK_RightControl:      return 0xE014;
    case kVK_Option:            return 0x11;    // Alt
    case kVK_RightOption:       return 0xE011;  // AltGr
    case kVK_CapsLock:          return 0x58;
    case kVK_F1:  return 0x05;  case kVK_F2:  return 0x06;  case kVK_F3:  return 0x04;  case kVK_F4:  return 0x0C;
    case kVK_F5:  return 0x03;  case kVK_F6:  return 0x0B;  case kVK_F7:  return 0x83;  case kVK_F8:  return 0x0A;
    case kVK_F9:  return 0x01;  case kVK_F10: return 0x09;  case kVK_F11: return 0x78;  case kVK_F12: return 0x07;
    case kVK_F13:               return 0xE07C;  // Print Screen
    case kVK_F14:               return 0x7E;    // Scroll Lock
    case kVK_F15:               return 0xE114;  // Pause
    case kVK_Help:              return 0xE070;  // Insert
    case kVK_Home:              return 0xE06C;
    case kVK_End:               return 0xE069;
    case kVK_PageUp:            return 0xE07D;
    case kVK_PageDown:          return 0xE07A;
    case kVK_ForwardDelete:     return 0xE071;
    case kVK_LeftArrow:         return 0xE06B;
    case kVK_RightArrow:        return 0xE074;
    case kVK_UpArrow:           return 0xE075;
    case kVK_DownArrow:         return 0xE072;
    case kVK_ANSI_KeypadClear:  return 0x77;    // Num Lock
    case kVK_ANSI_KeypadDivide: return 0xE04A;
    case kVK_ANSI_KeypadMultiply: return 0x7C;
    case kVK_ANSI_KeypadMinus:  return 0x7B;
    case kVK_ANSI_KeypadPlus:   return 0x79;
    case kVK_ANSI_KeypadEnter:  return 0xE05A;
    case kVK_ANSI_KeypadDecimal: return 0x71;
    case kVK_ANSI_Keypad0: return 0x70;  case kVK_ANSI_Keypad1: return 0x69;  case kVK_ANSI_Keypad2: return 0x72;
    case kVK_ANSI_Keypad3: return 0x7A;  case kVK_ANSI_Keypad4: return 0x6B;  case kVK_ANSI_Keypad5: return 0x73;
    case kVK_ANSI_Keypad6: return 0x74;  case kVK_ANSI_Keypad7: return 0x6C;  case kVK_ANSI_Keypad8: return 0x75;
    case kVK_ANSI_Keypad9: return 0x7D;
    default: return 0;
  }
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// board session

@class MonitorView;
@class ConsoleWindowController;

@protocol BoardSessionDelegate
- (void)boardOutput:(NSString *)text;
- (void)boardStopped:(NSString *)reason;
- (void)boardStarted;
@end


@interface BoardSession : NSObject
@property (strong) Example * example;
@property (weak) id<BoardSessionDelegate> delegate;
@property (readonly) emulink::Shared * link;
@property (readonly) BOOL running;
- (instancetype)initWithExample:(Example *)example;
- (BOOL)start;
- (void)stop;
- (void)reset;
- (void)sendInput:(emulink::InputEvent)ev;
- (void)sendConsole:(NSData *)data;
@end


@implementation BoardSession {
  NSString *         _shmName;
  emulink::Shared *  _link;
  NSTask *           _task;
  NSPipe *           _stdinPipe;
  NSPipe *           _stdoutPipe;
  BOOL               _stopping;
  int                _restarts;
  AudioUnit          _audioUnit;
}

static int s_sessionCounter = 0;

- (instancetype)initWithExample:(Example *)example
{
  if ((self = [super init])) {
    _example = example;
    _shmName = [NSString stringWithFormat:@"/fabglemu.%d.%d", getpid(), ++s_sessionCounter];
    shm_unlink(_shmName.UTF8String);
    int fd = shm_open(_shmName.UTF8String, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0)
      return nil;
    if (ftruncate(fd, emulink::sharedSize()) != 0) {
      close(fd);
      return nil;
    }
    void * p = mmap(nullptr, emulink::sharedSize(), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED)
      return nil;
    _link = (emulink::Shared *) p;
    [self resetLink];
    [self startAudio];
  }
  return self;
}


- (void)dealloc
{
  [self stop];
  if (_audioUnit) {
    AudioOutputUnitStop(_audioUnit);
    AudioComponentInstanceDispose(_audioUnit);
  }
  if (_link) {
    munmap(_link, emulink::sharedSize());
    shm_unlink(_shmName.UTF8String);
  }
}


- (emulink::Shared *)link
{
  return _link;
}


- (BOOL)running
{
  return _task.running;
}


- (void)resetLink
{
  memset((void *) _link, 0, offsetof(emulink::Shared, frames));
  _link->magic        = emulink::MAGIC;
  _link->version      = emulink::VERSION;
  _link->structSize   = sizeof(emulink::Shared);
  _link->frameLatest  = 0xffffffff;
  _link->frameReading = 3;
}


static OSStatus audioRender(void * ref, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 frames, AudioBufferList * io)
{
  auto link = (emulink::Shared *) ref;
  float * out = (float *) io->mBuffers[0].mData;
  uint32_t r = link->audioRead.load();
  uint32_t w = link->audioWrite.load();
  uint32_t avail = w - r;
  if (avail > (uint32_t) emulink::AUDIO_RING_SIZE) {   // the board restarted: resync
    r = w;
    avail = 0;
  }
  for (UInt32 i = 0; i < frames; ++i) {
    if (avail) {
      out[i] = link->audio[r & (emulink::AUDIO_RING_SIZE - 1)] / 32768.0f;
      ++r;
      --avail;
    } else
      out[i] = 0;
  }
  link->audioRead.store(r);
  return noErr;
}


- (void)startAudio
{
  AudioComponentDescription desc = { kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0 };
  AudioComponent comp = AudioComponentFindNext(nullptr, &desc);
  if (!comp || AudioComponentInstanceNew(comp, &_audioUnit) != noErr)
    return;
  AudioStreamBasicDescription fmt = { };
  fmt.mSampleRate       = emulink::AUDIO_RATE;
  fmt.mFormatID         = kAudioFormatLinearPCM;
  fmt.mFormatFlags      = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
  fmt.mChannelsPerFrame = 1;
  fmt.mBitsPerChannel   = 32;
  fmt.mBytesPerFrame    = 4;
  fmt.mFramesPerPacket  = 1;
  fmt.mBytesPerPacket   = 4;
  AudioUnitSetProperty(_audioUnit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fmt, sizeof(fmt));
  AURenderCallbackStruct cb = { audioRender, _link };
  AudioUnitSetProperty(_audioUnit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof(cb));
  if (AudioUnitInitialize(_audioUnit) == noErr)
    AudioOutputUnitStart(_audioUnit);
}


- (BOOL)start
{
  return [self launch:NO];
}


- (BOOL)launch:(BOOL)restarted
{
  [self resetLink];
  _stopping = NO;

  NSUserDefaults * defs = [NSUserDefaults standardUserDefaults];
  NSMutableDictionary * env = [[NSProcessInfo processInfo].environment mutableCopy];
  env[@"FABGL_EMU_SHM"]     = _shmName;
  env[@"FABGL_EMU_EXAMPLE"] = _example.name;
  NSString * sd = [defs stringForKey:kSDFolderKey];
  if (sd.length)
    env[@"FABGL_EMU_SD"] = sd;
  if (restarted)
    env[@"FABGL_EMU_RESTARTED"] = @"1";
  else
    [env removeObjectForKey:@"FABGL_EMU_RESTARTED"];
  [env removeObjectForKey:@"FABGL_EMU_SCREENSHOT"];
  [env removeObjectForKey:@"FABGL_EMU_EXIT_AFTER"];

  _task = [NSTask new];
  _task.executableURL = [NSURL fileURLWithPath:_example.boardPath];
  _task.environment   = env;
  _task.currentDirectoryURL = [NSURL fileURLWithPath:NSHomeDirectory()];
  _stdinPipe  = [NSPipe pipe];
  _stdoutPipe = [NSPipe pipe];
  _task.standardInput  = _stdinPipe;
  _task.standardOutput = _stdoutPipe;
  _task.standardError  = _stdoutPipe;

  __weak BoardSession * weakSelf = self;
  _stdoutPipe.fileHandleForReading.readabilityHandler = ^(NSFileHandle * h) {
    NSData * data = h.availableData;
    if (data.length == 0) {
      h.readabilityHandler = nil;
      return;
    }
    NSString * s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] ?: [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding];
    dispatch_async(dispatch_get_main_queue(), ^{
      [weakSelf.delegate boardOutput:s];
    });
  };
  _task.terminationHandler = ^(NSTask * t) {
    dispatch_async(dispatch_get_main_queue(), ^{
      [weakSelf taskEnded:t];
    });
  };

  NSError * err = nil;
  if (![_task launchAndReturnError:&err]) {
    [self.delegate boardStopped:[NSString stringWithFormat:@"Unable to start the board: %@", err.localizedDescription]];
    return NO;
  }
  [self.delegate boardStarted];
  return YES;
}


- (void)taskEnded:(NSTask *)t
{
  if (t != _task)
    return;
  if (_stopping)
    return;
  int status = t.terminationStatus;
  if (t.terminationReason == NSTaskTerminationReasonExit && status == 3) {
    // esp_restart()
    [self.delegate boardOutput:@"\n--- esp_restart(): restarting the board ---\n"];
    [self launch:YES];
    return;
  }
  NSString * reason;
  if (t.terminationReason == NSTaskTerminationReasonUncaughtSignal)
    reason = [NSString stringWithFormat:@"The board crashed (%s)", strsignal(status)];
  else
    reason = [NSString stringWithFormat:@"The board stopped (exit code %d)", status];
  [self.delegate boardStopped:reason];
}


- (void)stop
{
  _stopping = YES;
  if (_task.running) {
    [_task terminate];
    // SIGTERM is not handled by the board: wait a moment, then kill
    for (int i = 0; i < 50 && _task.running; ++i)
      usleep(10000);
    if (_task.running)
      kill(_task.processIdentifier, SIGKILL);
  }
  _stdoutPipe.fileHandleForReading.readabilityHandler = nil;
  _task = nil;
}


- (void)reset
{
  [self stop];
  [self.delegate boardOutput:@"\n--- reset ---\n"];
  [self launch:NO];
}


- (void)sendInput:(emulink::InputEvent)ev
{
  if (!_link)
    return;
  uint32_t w = _link->inputWrite.load();
  if (w - _link->inputRead.load() >= (uint32_t) emulink::INPUT_RING_SIZE)
    return;   // full: the board is not reading
  _link->input[w & (emulink::INPUT_RING_SIZE - 1)] = ev;
  _link->inputWrite.store(w + 1);
}


- (void)sendConsole:(NSData *)data
{
  if (!_task.running)
    return;
  @try {
    [_stdinPipe.fileHandleForWriting writeData:data];
  } @catch (NSException *) {
  }
}

@end


///////////////////////////////////////////////////////////////////////////////////////////////////
// monitor view

@interface MonitorView : NSView
@property (weak) BoardSession * session;
@property (nonatomic) BOOL sharpPixels;
@property (readonly) BOOL mouseCaptured;
@property (copy) void (^onStatusChange)(void);
- (void)releaseMouse;
- (void)releaseAllKeys;
- (void)setMessage:(NSString *)message;
- (CGImageRef)currentImage CF_RETURNS_NOT_RETAINED;
- (NSString *)modeDescription;
@end


@implementation MonitorView {
  CALayer *      _screen;
  CATextLayer *  _message;
  NSTimer *      _timer;
  uint32_t       _lastSeq;
  uint32_t       _width, _height;
  NSString *     _mode;
  CGImageRef     _image;
  BOOL           _captured;
  NSUInteger     _modifierFlags;
  uint8_t        _buttons;
  double         _wheel;
  NSString *     _messageText;
  CFTimeInterval _lastFrameTime;
  BOOL           _iso;
}

- (instancetype)initWithFrame:(NSRect)frame
{
  if ((self = [super initWithFrame:frame])) {
    self.wantsLayer = YES;
    self.layer.backgroundColor = NSColor.blackColor.CGColor;
    _screen = [CALayer layer];
    _screen.contentsGravity = kCAGravityResize;
    _screen.backgroundColor = NSColor.blackColor.CGColor;
    [self.layer addSublayer:_screen];
    _message = [CATextLayer layer];
    _message.alignmentMode = kCAAlignmentCenter;
    _message.foregroundColor = [NSColor colorWithWhite:0.75 alpha:1].CGColor;
    _message.fontSize = 15;
    _message.font = (__bridge CFTypeRef) [NSFont systemFontOfSize:15 weight:NSFontWeightMedium];
    _message.wrapped = YES;
    [self.layer addSublayer:_message];
    _iso = KBGetLayoutType(LMGetKbdType()) == kKeyboardISO;
    _timer = [NSTimer timerWithTimeInterval:1.0 / 120 target:self selector:@selector(tick) userInfo:nil repeats:YES];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
  }
  return self;
}


- (void)dealloc
{
  if (_image)
    CGImageRelease(_image);
}


- (void)removeFromSuperview
{
  [_timer invalidate];
  [self releaseMouse];
  [super removeFromSuperview];
}


- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isFlipped { return YES; }


- (void)setSharpPixels:(BOOL)value
{
  _sharpPixels = value;
  _screen.magnificationFilter = value ? kCAFilterNearest : kCAFilterLinear;
  _screen.minificationFilter  = kCAFilterLinear;
}


// 4:3 picture centered in the view (a VGA monitor shows every mode at 4:3)
- (NSRect)screenRect
{
  NSRect b = self.bounds;
  CGFloat w = b.size.width, h = b.size.height;
  if (w * 3 > h * 4)
    w = h * 4 / 3;
  else
    h = w * 3 / 4;
  return NSMakeRect(floor((b.size.width - w) / 2), floor((b.size.height - h) / 2), floor(w), floor(h));
}


- (void)layout
{
  [super layout];
  [CATransaction begin];
  [CATransaction setDisableActions:YES];
  _screen.frame = [self screenRect];
  CGFloat mh = 60;
  _message.frame = CGRectMake(20, (self.bounds.size.height - mh) / 2, self.bounds.size.width - 40, mh);
  _message.contentsScale = self.window.backingScaleFactor ?: 2;
  _screen.contentsScale = self.window.backingScaleFactor ?: 2;
  [CATransaction commit];
}


- (void)setMessage:(NSString *)message
{
  _messageText = [message copy];
}


- (void)tick
{
  auto link = _session.link;
  NSString * msg = _messageText;
  if (link) {
    bool signal = link->videoSignal.load() != 0;
    if (auto f = emulink::beginRead(link)) {
      if (signal && f->seq != _lastSeq && f->width && f->height) {
        _lastSeq = f->seq;
        uint32_t w = f->width, h = f->height;
        NSMutableData * data = [NSMutableData dataWithLength:w * h * 4];
        auto dst = (uint8_t *) data.mutableBytes;
        for (uint32_t y = 0; y < h; ++y)
          memcpy(dst + y * w * 4, &f->pixels[y * emulink::MAX_WIDTH], w * 4);
        NSString * mode = [NSString stringWithFormat:@"%ux%u @ %.1f Hz, %.2f MHz", w, h, f->refreshRate, f->pixelClock];
        emulink::endRead(link);
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef) data);
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGImageRef img = CGImageCreate(w, h, 8, 32, w * 4, cs, (CGBitmapInfo) kCGBitmapByteOrder32Little | (CGBitmapInfo) kCGImageAlphaNoneSkipFirst, provider, nullptr, false, kCGRenderingIntentDefault);
        CGColorSpaceRelease(cs);
        CGDataProviderRelease(provider);
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        _screen.contents = (__bridge id) img;
        [CATransaction commit];
        if (_image)
          CGImageRelease(_image);
        _image = img;
        if (w != _width || h != _height || ![mode isEqualToString:_mode]) {
          _width = w;
          _height = h;
          _mode = mode;
          if (_onStatusChange)
            _onStatusChange();
        }
      } else
        emulink::endRead(link);
    }
    if (!signal && !msg) {
      msg = @"No signal";
      if (_screen.contents) {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        _screen.contents = nil;
        [CATransaction commit];
        _mode = nil;
        if (_onStatusChange)
          _onStatusChange();
      }
    }
  }
  if (![_message.string isEqual:msg ?: @""]) {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _message.string = msg ?: @"";
    [CATransaction commit];
  }
}


- (CGImageRef)currentImage
{
  return _image;
}


- (NSString *)modeDescription
{
  return _mode;
}


// keyboard

- (void)sendKey:(uint16_t)code down:(BOOL)down
{
  if (!code)
    return;
  emulink::InputEvent ev = { };
  ev.type = down ? emulink::InputType::KeyDown : emulink::InputType::KeyUp;
  ev.code = code;
  [_session sendInput:ev];
}


- (void)keyDown:(NSEvent *)event
{
  if (event.modifierFlags & NSEventModifierFlagCommand)
    return;   // app shortcuts
  [self sendKey:ps2Code(event.keyCode, _iso) down:YES];
}


- (void)keyUp:(NSEvent *)event
{
  [self sendKey:ps2Code(event.keyCode, _iso) down:NO];
}


- (void)flagsChanged:(NSEvent *)event
{
  NSUInteger flags = event.modifierFlags;
  NSUInteger changed = flags ^ _modifierFlags;
  _modifierFlags = flags;
  if (event.keyCode == kVK_Command || event.keyCode == kVK_RightCommand) {
    // Command is reserved to the app; it also releases the captured mouse
    if (flags & NSEventModifierFlagCommand)
      [self releaseMouse];
    return;
  }
  if (event.keyCode == kVK_CapsLock) {
    // macOS reports the lock state: a PS/2 keyboard sends a press and a release at every hit
    [self sendKey:0x58 down:YES];
    [self sendKey:0x58 down:NO];
    return;
  }
  // device dependent bits tell left and right apart
  static struct { unsigned short key; NSUInteger mask; } const mods[] = {
    { kVK_Shift, NX_DEVICELSHIFTKEYMASK }, { kVK_RightShift, NX_DEVICERSHIFTKEYMASK },
    { kVK_Control, NX_DEVICELCTLKEYMASK }, { kVK_RightControl, NX_DEVICERCTLKEYMASK },
    { kVK_Option, NX_DEVICELALTKEYMASK },  { kVK_RightOption, NX_DEVICERALTKEYMASK },
  };
  for (auto const & m : mods)
    if (m.key == event.keyCode) {
      [self sendKey:ps2Code(event.keyCode, _iso) down:(flags & m.mask) != 0];
      return;
    }
  (void) changed;
}


- (void)releaseAllKeys
{
  emulink::InputEvent ev = { };
  ev.type = emulink::InputType::ReleaseAll;
  [_session sendInput:ev];
  // release the modifiers still pressed
  static unsigned short const keys[] = { kVK_Shift, kVK_RightShift, kVK_Control, kVK_RightControl, kVK_Option, kVK_RightOption };
  for (auto k : keys)
    [self sendKey:ps2Code(k, _iso) down:NO];
  _modifierFlags = 0;
}


// mouse: captured at the first click (the board must have enabled a PS/2 mouse); Command releases it

- (BOOL)mouseCaptured
{
  return _captured;
}


- (void)captureMouse
{
  if (_captured || !_session.link || !(_session.link->status.load() & emulink::STATUS_MOUSE))
    return;
  _captured = YES;
  [NSCursor hide];
  CGAssociateMouseAndMouseCursorPosition(false);
  // keep the (invisible) cursor inside the window
  NSRect r = [self.window convertRectToScreen:[self convertRect:[self screenRect] toView:nil]];
  CGFloat screenH = NSScreen.screens.firstObject.frame.size.height;
  CGWarpMouseCursorPosition(CGPointMake(NSMidX(r), screenH - NSMidY(r)));
  if (_onStatusChange)
    _onStatusChange();
}


- (void)releaseMouse
{
  if (!_captured)
    return;
  _captured = NO;
  CGAssociateMouseAndMouseCursorPosition(true);
  [NSCursor unhide];
  _buttons = 0;
  [self sendMouseDX:0 dy:0 dz:0];
  if (_onStatusChange)
    _onStatusChange();
}


- (void)sendMouseDX:(int)dx dy:(int)dy dz:(int)dz
{
  emulink::InputEvent ev = { };
  ev.type    = emulink::InputType::Mouse;
  ev.buttons = _buttons;
  ev.dx      = (int16_t) dx;
  ev.dy      = (int16_t) dy;
  ev.dz      = (int16_t) dz;
  [_session sendInput:ev];
}


- (void)mouseMovedEvent:(NSEvent *)e
{
  if (_captured)
    [self sendMouseDX:(int) lround(e.deltaX) dy:(int) lround(e.deltaY) dz:0];
}

- (void)mouseMoved:(NSEvent *)e        { [self mouseMovedEvent:e]; }
- (void)mouseDragged:(NSEvent *)e      { [self mouseMovedEvent:e]; }
- (void)rightMouseDragged:(NSEvent *)e { [self mouseMovedEvent:e]; }
- (void)otherMouseDragged:(NSEvent *)e { [self mouseMovedEvent:e]; }

- (void)button:(uint8_t)mask down:(BOOL)down
{
  if (!_captured) {
    if (down && mask == 1)
      [self captureMouse];
    return;
  }
  _buttons = down ? (_buttons | mask) : (_buttons & ~mask);
  [self sendMouseDX:0 dy:0 dz:0];
}

- (void)mouseDown:(NSEvent *)e       { [self.window makeFirstResponder:self]; [self button:1 down:YES]; }
- (void)mouseUp:(NSEvent *)e         { [self button:1 down:NO]; }
- (void)rightMouseDown:(NSEvent *)e  { [self button:2 down:YES]; }
- (void)rightMouseUp:(NSEvent *)e    { [self button:2 down:NO]; }
- (void)otherMouseDown:(NSEvent *)e  { [self button:4 down:YES]; }
- (void)otherMouseUp:(NSEvent *)e    { [self button:4 down:NO]; }

- (void)scrollWheel:(NSEvent *)e
{
  if (!_captured)
    return;
  _wheel += e.hasPreciseScrollingDeltas ? e.scrollingDeltaY / 12.0 : e.scrollingDeltaY;
  int notches = (int) _wheel;
  if (notches) {
    _wheel -= notches;
    [self sendMouseDX:0 dy:0 dz:-notches];   // PS/2: positive = down
  }
}


- (void)viewDidMoveToWindow
{
  [super viewDidMoveToWindow];
  [self.window setAcceptsMouseMovedEvents:YES];
}

@end


///////////////////////////////////////////////////////////////////////////////////////////////////
// console window (UART0: printf output, input for the apps that read the serial port)

@interface ConsoleTextView : NSTextView
@property (copy) void (^onInput)(NSData *);
@end

@implementation ConsoleTextView

- (void)keyDown:(NSEvent *)event
{
  if (event.modifierFlags & NSEventModifierFlagCommand) {
    [super keyDown:event];
    return;
  }
  NSString * s = nil;
  switch (event.keyCode) {
    case kVK_Return:
    case kVK_ANSI_KeypadEnter: s = @"\r"; break;
    case kVK_Delete:           s = @"\x08"; break;
    case kVK_ForwardDelete:    s = @"\x1b[3~"; break;
    case kVK_Escape:           s = @"\x1b"; break;
    case kVK_UpArrow:          s = @"\x1b[A"; break;
    case kVK_DownArrow:        s = @"\x1b[B"; break;
    case kVK_RightArrow:       s = @"\x1b[C"; break;
    case kVK_LeftArrow:        s = @"\x1b[D"; break;
    default:                   s = event.characters; break;
  }
  if (s.length && _onInput)
    _onInput([s dataUsingEncoding:NSUTF8StringEncoding]);
}

- (void)paste:(id)sender
{
  NSString * s = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
  if (s.length && _onInput)
    _onInput([[s stringByReplacingOccurrencesOfString:@"\n" withString:@"\r"] dataUsingEncoding:NSUTF8StringEncoding]);
}

@end


@interface ConsoleWindowController : NSWindowController
@property (copy) void (^onInput)(NSData *);
- (void)append:(NSString *)text;
- (void)clear;
@end

@implementation ConsoleWindowController {
  ConsoleTextView * _text;
  BOOL _inEscape;
  BOOL _lastCR;
}

- (instancetype)init
{
  NSWindow * w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 720, 420)
                                             styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
                                               backing:NSBackingStoreBuffered defer:NO];
  w.title = @"Serial Console";
  w.releasedWhenClosed = NO;
  w.frameAutosaveName = @"ConsoleWindow";
  if ((self = [super initWithWindow:w])) {
    NSScrollView * sv = [[NSScrollView alloc] initWithFrame:w.contentView.bounds];
    sv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    sv.hasVerticalScroller = YES;
    _text = [[ConsoleTextView alloc] initWithFrame:sv.bounds];
    _text.autoresizingMask = NSViewWidthSizable;
    _text.editable = NO;
    _text.selectable = YES;
    _text.richText = NO;
    _text.font = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightRegular];
    _text.backgroundColor = [NSColor colorWithWhite:0.08 alpha:1];
    _text.textColor = [NSColor colorWithRed:0.8 green:0.95 blue:0.8 alpha:1];
    _text.textContainerInset = NSMakeSize(6, 6);
    __weak ConsoleWindowController * weakSelf = self;
    _text.onInput = ^(NSData * d) {
      if (weakSelf.onInput)
        weakSelf.onInput(d);
    };
    sv.documentView = _text;
    w.contentView = sv;
    [w center];
  }
  return self;
}

- (void)showWindow:(id)sender
{
  [super showWindow:sender];
  [self.window makeFirstResponder:_text];
}

- (void)clear
{
  _text.string = @"";
}

// minimal terminal: CR/LF, backspace, ANSI escape sequences removed
- (void)append:(NSString *)input
{
  NSMutableString * s = [NSMutableString stringWithCapacity:input.length];
  for (NSUInteger i = 0; i < input.length; ++i) {
    unichar c = [input characterAtIndex:i];
    if (_inEscape) {
      if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '~')
        _inEscape = NO;
      continue;
    }
    if (c == 0x1b) {
      _inEscape = YES;
      continue;
    }
    if (c == '\r') {
      _lastCR = YES;
      [s appendString:@"\n"];
      continue;
    }
    if (c == '\n') {
      if (!_lastCR)
        [s appendString:@"\n"];
      _lastCR = NO;
      continue;
    }
    _lastCR = NO;
    if (c == 0x08 || c == 0x7f) {
      if (s.length)
        [s deleteCharactersInRange:NSMakeRange(s.length - 1, 1)];
      else if (_text.textStorage.length)
        [_text.textStorage deleteCharactersInRange:NSMakeRange(_text.textStorage.length - 1, 1)];
      continue;
    }
    if (c < 32 && c != '\t')
      continue;
    [s appendFormat:@"%C", c];
  }
  if (!s.length)
    return;
  NSScrollView * sv = _text.enclosingScrollView;
  BOOL atBottom = NSMaxY(sv.contentView.bounds) >= NSMaxY(_text.frame) - 4;
  NSDictionary * attrs = @{ NSFontAttributeName: _text.font, NSForegroundColorAttributeName: _text.textColor };
  [_text.textStorage appendAttributedString:[[NSAttributedString alloc] initWithString:s attributes:attrs]];
  // keep the last 300 KB
  if (_text.textStorage.length > 400000)
    [_text.textStorage deleteCharactersInRange:NSMakeRange(0, _text.textStorage.length - 300000)];
  if (atBottom)
    [_text scrollToEndOfDocument:nil];
}

@end


///////////////////////////////////////////////////////////////////////////////////////////////////
// monitor window

@interface MonitorWindowController : NSWindowController <NSWindowDelegate, BoardSessionDelegate>
@property (readonly) BoardSession * session;
@property (readonly) MonitorView * monitor;
@property (strong) ConsoleWindowController * console;
- (instancetype)initWithExample:(Example *)example console:(ConsoleWindowController *)console;
@end

@implementation MonitorWindowController {
  BoardSession * _session;
  MonitorView *  _monitor;
  NSTextField *  _status;
  NSTimer *      _statusTimer;
}

static constexpr CGFloat STATUS_HEIGHT = 24;

- (instancetype)initWithExample:(Example *)example console:(ConsoleWindowController *)console
{
  NSWindow * w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 960, 720 + STATUS_HEIGHT)
                                             styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
                                               backing:NSBackingStoreBuffered defer:NO];
  w.releasedWhenClosed = NO;
  w.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
  w.backgroundColor = NSColor.blackColor;
  w.contentMinSize = NSMakeSize(320, 240 + STATUS_HEIGHT);
  if ((self = [super initWithWindow:w])) {
    w.delegate = self;
    _console = console;
    _session = [[BoardSession alloc] initWithExample:example];
    _session.delegate = self;

    NSView * content = w.contentView;
    _monitor = [[MonitorView alloc] initWithFrame:NSMakeRect(0, STATUS_HEIGHT, content.bounds.size.width, content.bounds.size.height - STATUS_HEIGHT)];
    _monitor.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    _monitor.session = _session;
    _monitor.sharpPixels = [[NSUserDefaults standardUserDefaults] boolForKey:kSharpPixelsKey];
    [content addSubview:_monitor];

    _status = [NSTextField labelWithString:@""];
    _status.frame = NSMakeRect(10, 4, content.bounds.size.width - 20, 16);
    _status.autoresizingMask = NSViewWidthSizable;
    _status.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    _status.textColor = [NSColor colorWithWhite:0.6 alpha:1];
    _status.lineBreakMode = NSLineBreakByTruncatingTail;
    [content addSubview:_status];

    __weak MonitorWindowController * weakSelf = self;
    _monitor.onStatusChange = ^{ [weakSelf updateStatus]; };
    _statusTimer = [NSTimer scheduledTimerWithTimeInterval:0.2 repeats:YES block:^(NSTimer *) { [weakSelf updateStatus]; }];

    console.onInput = ^(NSData * d) { [weakSelf.session sendConsole:d]; };

    w.title = example.name;
    w.frameAutosaveName = @"MonitorWindow";
    if (![w setFrameUsingName:@"MonitorWindow"])
      [w center];
  }
  return self;
}


- (BoardSession *)session { return _session; }
- (MonitorView *)monitor  { return _monitor; }


- (void)start
{
  [self showWindow:nil];
  [self.window makeFirstResponder:_monitor];
  [_console clear];
  [_session start];
}


- (void)updateStatus
{
  auto link = _session.link;
  if (!link)
    return;
  uint32_t st = link->status.load();
  NSMutableArray * parts = [NSMutableArray array];
  NSString * mode = _monitor.modeDescription;
  [parts addObject:mode ?: @"no signal"];
  if (st & emulink::STATUS_KEYBOARD)
    [parts addObject:[NSString stringWithFormat:@"⌨ %@%@%@",
                      st & emulink::STATUS_LED_NUM ? @"NUM " : @"",
                      st & emulink::STATUS_LED_CAPS ? @"CAPS " : @"",
                      st & emulink::STATUS_LED_SCROLL ? @"SCROLL" : @""]];
  if (st & emulink::STATUS_MOUSE)
    [parts addObject:_monitor.mouseCaptured ? @"mouse captured (⌘ releases)" : @"click to capture the mouse"];
  if (st & emulink::STATUS_SDCARD)
    [parts addObject:@"SD"];
  if (st & emulink::STATUS_WIFI)
    [parts addObject:@"WiFi"];
  if (st & emulink::STATUS_SOUND)
    [parts addObject:@"♪"];
  NSString * s = [parts componentsJoinedByString:@"   ·   "];
  if (![_status.stringValue isEqualToString:s])
    _status.stringValue = s;
}


// keep 4:3 (plus the status bar) when the user resizes the window
- (NSSize)windowWillResize:(NSWindow *)sender toSize:(NSSize)frameSize
{
  NSRect content = [sender contentRectForFrameRect:NSMakeRect(0, 0, frameSize.width, frameSize.height)];
  CGFloat h = round(content.size.width * 3 / 4) + STATUS_HEIGHT;
  content.size.height = h;
  return [sender frameRectForContentRect:content].size;
}


- (void)windowDidResignKey:(NSNotification *)n
{
  [_monitor releaseMouse];
  [_monitor releaseAllKeys];
}


- (void)windowWillClose:(NSNotification *)n
{
  [_statusTimer invalidate];
  [_monitor releaseMouse];
  [_session stop];
  [_monitor removeFromSuperview];
  [[NSNotificationCenter defaultCenter] postNotificationName:@"MonitorClosed" object:self];
}


- (void)boardOutput:(NSString *)text
{
  [_console append:text];
}


- (void)boardStarted
{
  [_monitor setMessage:nil];
}


- (void)boardStopped:(NSString *)reason
{
  [_monitor releaseMouse];
  [_monitor setMessage:[reason stringByAppendingString:@"\nBoard ▸ Reset (⇧⌘R) starts it again. The serial console (⌘K) shows its output."]];
  [_console append:[NSString stringWithFormat:@"\n--- %@ ---\n", reason]];
}

@end


///////////////////////////////////////////////////////////////////////////////////////////////////
// launcher window

@interface LauncherWindowController : NSWindowController <NSTableViewDataSource, NSTableViewDelegate, NSSearchFieldDelegate>
@property (copy) void (^onRun)(Example *);
- (Example *)selectedExample;
@end

@implementation LauncherWindowController {
  NSArray<Example *> * _all;
  NSMutableArray *     _rows;    // NSString (category header) or Example
  NSTableView *        _table;
  NSImageView *        _image;
  NSTextView *         _readme;
  NSTextField *        _title;
  NSTextField *        _sdLabel;
  NSSearchField *      _search;
  NSButton *           _run;
}

- (instancetype)initWithExamples:(NSArray<Example *> *)examples
{
  NSWindow * w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 1040, 680)
                                             styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
                                               backing:NSBackingStoreBuffered defer:NO];
  w.title = @"FabGL Emulator";
  w.releasedWhenClosed = NO;
  w.contentMinSize = NSMakeSize(760, 480);
  if ((self = [super initWithWindow:w])) {
    _all = examples;
    [self buildUI];
    [self filter:@""];
    w.frameAutosaveName = @"LauncherWindow";
    if (![w setFrameUsingName:@"LauncherWindow"])
      [w center];
    // select the last app run
    NSString * last = [[NSUserDefaults standardUserDefaults] stringForKey:kLastExampleKey];
    NSInteger sel = -1;
    for (NSInteger i = 0; i < (NSInteger) _rows.count; ++i)
      if ([_rows[i] isKindOfClass:[Example class]] && (sel < 0 || [((Example *) _rows[i]).name isEqualToString:last]))
        sel = i;
    if (sel >= 0) {
      [_table selectRowIndexes:[NSIndexSet indexSetWithIndex:sel] byExtendingSelection:NO];
      [_table scrollRowToVisible:sel];
    }
  }
  return self;
}


- (void)buildUI
{
  NSView * content = self.window.contentView;
  CGFloat W = content.bounds.size.width, H = content.bounds.size.height;
  CGFloat listW = 260, bottom = 52;

  // list
  _search = [[NSSearchField alloc] initWithFrame:NSMakeRect(12, H - 40, listW - 12, 28)];
  _search.autoresizingMask = NSViewMinYMargin;
  _search.placeholderString = @"Search apps";
  _search.delegate = self;
  [content addSubview:_search];

  NSScrollView * sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, bottom, listW, H - bottom - 48)];
  sv.autoresizingMask = NSViewHeightSizable;
  sv.hasVerticalScroller = YES;
  sv.drawsBackground = NO;
  _table = [[NSTableView alloc] initWithFrame:sv.bounds];
  NSTableColumn * col = [[NSTableColumn alloc] initWithIdentifier:@"name"];
  col.width = listW - 20;
  [_table addTableColumn:col];
  _table.headerView = nil;
  _table.style = NSTableViewStyleSourceList;
  _table.rowHeight = 24;
  _table.dataSource = self;
  _table.delegate = self;
  _table.target = self;
  _table.doubleAction = @selector(runSelected:);
  sv.documentView = _table;
  [content addSubview:sv];

  NSBox * sep = [[NSBox alloc] initWithFrame:NSMakeRect(listW, bottom, 1, H - bottom)];
  sep.boxType = NSBoxSeparator;
  sep.autoresizingMask = NSViewHeightSizable;
  [content addSubview:sep];

  // details
  CGFloat x = listW + 20, dw = W - x - 20;
  _title = [NSTextField labelWithString:@""];
  _title.font = [NSFont systemFontOfSize:24 weight:NSFontWeightBold];
  _title.frame = NSMakeRect(x, H - 50, dw - 140, 32);
  _title.autoresizingMask = NSViewWidthSizable | NSViewMinYMargin;
  [content addSubview:_title];

  _run = [NSButton buttonWithTitle:@"Run" target:self action:@selector(runSelected:)];
  _run.frame = NSMakeRect(W - 20 - 120, H - 48, 120, 32);
  _run.autoresizingMask = NSViewMinXMargin | NSViewMinYMargin;
  _run.bezelStyle = NSBezelStyleRounded;
  _run.keyEquivalent = @"\r";
  _run.controlSize = NSControlSizeLarge;
  [content addSubview:_run];

  CGFloat imgH = 300;
  _image = [[NSImageView alloc] initWithFrame:NSMakeRect(x, H - 60 - imgH, dw, imgH)];
  _image.autoresizingMask = NSViewWidthSizable | NSViewMinYMargin;
  _image.imageScaling = NSImageScaleProportionallyUpOrDown;
  _image.imageAlignment = NSImageAlignTopLeft;
  [content addSubview:_image];

  NSScrollView * rsv = [[NSScrollView alloc] initWithFrame:NSMakeRect(x, bottom + 8, dw, H - 60 - imgH - bottom - 16)];
  rsv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  rsv.hasVerticalScroller = YES;
  rsv.drawsBackground = NO;
  _readme = [[NSTextView alloc] initWithFrame:rsv.bounds];
  _readme.autoresizingMask = NSViewWidthSizable;
  _readme.editable = NO;
  _readme.drawsBackground = NO;
  _readme.textContainerInset = NSMakeSize(0, 4);
  rsv.documentView = _readme;
  [content addSubview:rsv];

  // bottom bar: SD card folder
  NSBox * sep2 = [[NSBox alloc] initWithFrame:NSMakeRect(0, bottom, W, 1)];
  sep2.boxType = NSBoxSeparator;
  sep2.autoresizingMask = NSViewWidthSizable;
  [content addSubview:sep2];

  _sdLabel = [NSTextField labelWithString:@""];
  _sdLabel.frame = NSMakeRect(16, 16, W - 360, 18);
  _sdLabel.autoresizingMask = NSViewWidthSizable;
  _sdLabel.lineBreakMode = NSLineBreakByTruncatingMiddle;
  _sdLabel.textColor = [NSColor secondaryLabelColor];
  [content addSubview:_sdLabel];

  NSButton * change = [NSButton buttonWithTitle:@"Change SD Card Folder…" target:self action:@selector(changeSD:)];
  change.frame = NSMakeRect(W - 340, 10, 190, 30);
  change.autoresizingMask = NSViewMinXMargin;
  [content addSubview:change];
  NSButton * show = [NSButton buttonWithTitle:@"Show in Finder" target:self action:@selector(showSD:)];
  show.frame = NSMakeRect(W - 146, 10, 130, 30);
  show.autoresizingMask = NSViewMinXMargin;
  [content addSubview:show];
  [self updateSDLabel];
}


+ (NSString *)sdFolder
{
  NSString * sd = [[NSUserDefaults standardUserDefaults] stringForKey:kSDFolderKey];
  if (!sd.length)
    sd = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/FabGLEmulator/SD"];
  return sd;
}


- (void)updateSDLabel
{
  _sdLabel.stringValue = [NSString stringWithFormat:@"SD card: %@", [[LauncherWindowController sdFolder] stringByAbbreviatingWithTildeInPath]];
}


- (void)changeSD:(id)sender
{
  NSOpenPanel * p = [NSOpenPanel openPanel];
  p.canChooseDirectories = YES;
  p.canChooseFiles = NO;
  p.canCreateDirectories = YES;
  p.prompt = @"Use as SD Card";
  p.message = @"Choose the folder that the emulated boards see as their SD card.";
  if ([p runModal] == NSModalResponseOK) {
    [[NSUserDefaults standardUserDefaults] setObject:p.URL.path forKey:kSDFolderKey];
    [self updateSDLabel];
  }
}


- (void)showSD:(id)sender
{
  NSString * sd = [LauncherWindowController sdFolder];
  [[NSFileManager defaultManager] createDirectoryAtPath:sd withIntermediateDirectories:YES attributes:nil error:nil];
  [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ [NSURL fileURLWithPath:sd] ]];
}


- (void)filter:(NSString *)text
{
  _rows = [NSMutableArray array];
  NSString * lastCat = nil;
  for (Example * e in _all) {
    if (text.length && [e.name rangeOfString:text options:NSCaseInsensitiveSearch].location == NSNotFound &&
        [e.summary rangeOfString:text options:NSCaseInsensitiveSearch].location == NSNotFound)
      continue;
    if (![e.category isEqualToString:lastCat]) {
      lastCat = e.category;
      [_rows addObject:categoryTitle(e.category)];
    }
    [_rows addObject:e];
  }
  [_table reloadData];
  for (NSInteger i = 0; i < (NSInteger) _rows.count; ++i)
    if ([_rows[i] isKindOfClass:[Example class]]) {
      [_table selectRowIndexes:[NSIndexSet indexSetWithIndex:i] byExtendingSelection:NO];
      break;
    }
  [self updateDetails];
}


- (void)controlTextDidChange:(NSNotification *)n
{
  [self filter:_search.stringValue];
}


- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv
{
  return _rows.count;
}


- (BOOL)tableView:(NSTableView *)tv isGroupRow:(NSInteger)row
{
  return [_rows[row] isKindOfClass:[NSString class]];
}


- (BOOL)tableView:(NSTableView *)tv shouldSelectRow:(NSInteger)row
{
  return [_rows[row] isKindOfClass:[Example class]];
}


- (NSView *)tableView:(NSTableView *)tv viewForTableColumn:(NSTableColumn *)col row:(NSInteger)row
{
  id item = _rows[row];
  NSTextField * t = [NSTextField labelWithString:[item isKindOfClass:[Example class]] ? ((Example *) item).name : item];
  if ([item isKindOfClass:[NSString class]]) {
    t.font = [NSFont systemFontOfSize:11 weight:NSFontWeightSemibold];
    t.textColor = [NSColor secondaryLabelColor];
  } else
    t.font = [NSFont systemFontOfSize:13];
  NSTableCellView * cell = [NSTableCellView new];
  [cell addSubview:t];
  t.translatesAutoresizingMaskIntoConstraints = NO;
  [NSLayoutConstraint activateConstraints:@[
    [t.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:6],
    [t.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-4],
    [t.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
  ]];
  return cell;
}


- (void)tableViewSelectionDidChange:(NSNotification *)n
{
  [self updateDetails];
}


- (Example *)selectedExample
{
  NSInteger row = _table.selectedRow;
  if (row < 0 || row >= (NSInteger) _rows.count || ![_rows[row] isKindOfClass:[Example class]])
    return nil;
  return _rows[row];
}


- (void)updateDetails
{
  Example * e = [self selectedExample];
  _run.enabled = e != nil;
  _title.stringValue = e ? e.name : @"";
  _image.image = e.screenshotPath ? [[NSImage alloc] initWithContentsOfFile:e.screenshotPath] : nil;
  _image.hidden = _image.image == nil;
  NSScrollView * rsv = _readme.enclosingScrollView;
  NSRect f = rsv.frame;
  CGFloat top = self.window.contentView.bounds.size.height - 60;
  CGFloat bottom = f.origin.y;
  if (_image.hidden)
    f.size.height = top - bottom;
  else
    f.size.height = _image.frame.origin.y - 12 - bottom;
  rsv.frame = f;
  [_readme.textStorage setAttributedString:e ? renderReadme(e.readme) : [NSAttributedString new]];
  [_readme scrollToBeginningOfDocument:nil];
}


- (void)runSelected:(id)sender
{
  Example * e = [self selectedExample];
  if (e && _onRun) {
    [[NSUserDefaults standardUserDefaults] setObject:e.name forKey:kLastExampleKey];
    _onRun(e);
  }
}

@end


///////////////////////////////////////////////////////////////////////////////////////////////////
// application

@interface AppDelegate : NSObject <NSApplicationDelegate, NSMenuItemValidation>
@end

@implementation AppDelegate {
  LauncherWindowController * _launcher;
  MonitorWindowController *  _monitor;
  ConsoleWindowController *  _console;
}


- (void)applicationDidFinishLaunching:(NSNotification *)n
{
  [self buildMenu];
  _console = [ConsoleWindowController new];
  _launcher = [[LauncherWindowController alloc] initWithExamples:loadExamples()];
  __weak AppDelegate * weakSelf = self;
  _launcher.onRun = ^(Example * e) { [weakSelf runExample:e]; };
  [_launcher showWindow:nil];
  [[NSNotificationCenter defaultCenter] addObserverForName:@"MonitorClosed" object:nil queue:nil usingBlock:^(NSNotification * note) {
    AppDelegate * s = weakSelf;
    if (s && note.object == s->_monitor) {
      s->_monitor = nil;
      [s->_launcher showWindow:nil];
    }
  }];
  [NSApp activateIgnoringOtherApps:YES];
}


- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app
{
  return YES;
}


- (void)applicationWillTerminate:(NSNotification *)n
{
  [_monitor.session stop];
}


- (void)runExample:(Example *)e
{
  if (_monitor) {
    MonitorWindowController * old = _monitor;
    _monitor = nil;
    [old close];
  }
  [[NSUserDefaults standardUserDefaults] setObject:[LauncherWindowController sdFolder] forKey:kSDFolderKey];
  _monitor = [[MonitorWindowController alloc] initWithExample:e console:_console];
  if (!_monitor.session) {
    NSAlert * a = [NSAlert new];
    a.messageText = @"Unable to create the shared memory of the board.";
    [a runModal];
    _monitor = nil;
    return;
  }
  [_launcher.window orderOut:nil];
  [_monitor start];
  // apps driven from the serial console
  if (e.console)
    [_console showWindow:nil];
}


- (void)showLauncher:(id)sender     { [_launcher showWindow:nil]; }
- (void)showConsole:(id)sender      { [_console showWindow:nil]; }
- (void)resetBoard:(id)sender       { [_console clear]; [_monitor.session reset]; [_monitor.window makeKeyAndOrderFront:nil]; }
- (void)stopBoard:(id)sender        { [_monitor close]; }
- (void)releaseMouse:(id)sender     { [_monitor.monitor releaseMouse]; }


- (void)toggleSharpPixels:(id)sender
{
  BOOL v = ![[NSUserDefaults standardUserDefaults] boolForKey:kSharpPixelsKey];
  [[NSUserDefaults standardUserDefaults] setBool:v forKey:kSharpPixelsKey];
  _monitor.monitor.sharpPixels = v;
}


- (void)actualSize:(id)sender
{
  [self setMonitorScale:1];
}


- (void)doubleSize:(id)sender
{
  [self setMonitorScale:1.5];
}


- (void)setMonitorScale:(CGFloat)scale
{
  NSWindow * w = _monitor.window;
  if (!w)
    return;
  NSRect content = [w contentRectForFrameRect:w.frame];
  CGFloat top = NSMaxY(content);
  content.size = NSMakeSize(640 * scale, 480 * scale + STATUS_HEIGHT);
  content.origin.y = top - content.size.height;
  [w setFrame:[w frameRectForContentRect:content] display:YES animate:YES];
}


- (void)saveScreenshot:(id)sender
{
  CGImageRef img = _monitor.monitor.currentImage;
  if (!img)
    return;
  NSSavePanel * p = [NSSavePanel savePanel];
  NSDateFormatter * df = [NSDateFormatter new];
  df.dateFormat = @"yyyy-MM-dd 'at' HH.mm.ss";
  p.nameFieldStringValue = [NSString stringWithFormat:@"%@ %@.png", _monitor.session.example.name, [df stringFromDate:[NSDate date]]];
  p.allowedContentTypes = @[ [UTType typeWithIdentifier:@"public.png"] ];
  if ([p runModal] != NSModalResponseOK)
    return;
  // the picture is saved with the 4:3 shape shown by the monitor
  size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
  size_t outW = w, outH = h;
  if (w * 3 > h * 4) outH = w * 3 / 4; else outW = h * 4 / 3;
  NSBitmapImageRep * rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:outW pixelsHigh:outH bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext * ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  NSGraphicsContext.currentContext = ctx;
  CGContextSetInterpolationQuality(ctx.CGContext, kCGInterpolationNone);
  CGContextDrawImage(ctx.CGContext, CGRectMake(0, 0, outW, outH), img);
  [NSGraphicsContext restoreGraphicsState];
  [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToURL:p.URL atomically:YES];
}


- (void)openSDFolder:(id)sender
{
  NSString * sd = [LauncherWindowController sdFolder];
  [[NSFileManager defaultManager] createDirectoryAtPath:sd withIntermediateDirectories:YES attributes:nil error:nil];
  [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:sd]];
}


- (void)openDataFolder:(id)sender
{
  NSString * data = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/FabGLEmulator"];
  [[NSFileManager defaultManager] createDirectoryAtPath:data withIntermediateDirectories:YES attributes:nil error:nil];
  [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:data]];
}


- (BOOL)validateMenuItem:(NSMenuItem *)item
{
  SEL a = item.action;
  if (a == @selector(resetBoard:) || a == @selector(stopBoard:) || a == @selector(saveScreenshot:) ||
      a == @selector(actualSize:) || a == @selector(doubleSize:))
    return _monitor != nil;
  if (a == @selector(releaseMouse:))
    return _monitor.monitor.mouseCaptured;
  if (a == @selector(toggleSharpPixels:))
    item.state = [[NSUserDefaults standardUserDefaults] boolForKey:kSharpPixelsKey] ? NSControlStateValueOn : NSControlStateValueOff;
  return YES;
}


- (void)buildMenu
{
  NSMenu * bar = [NSMenu new];

  NSMenuItem * appItem = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu * appMenu = [NSMenu new];
  [appMenu addItemWithTitle:@"About FabGL Emulator" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
  [appMenu addItem:[NSMenuItem separatorItem]];
  [appMenu addItemWithTitle:@"Hide FabGL Emulator" action:@selector(hide:) keyEquivalent:@"h"];
  [appMenu addItemWithTitle:@"Quit FabGL Emulator" action:@selector(terminate:) keyEquivalent:@"q"];
  appItem.submenu = appMenu;

  NSMenuItem * editItem = [bar addItemWithTitle:@"Edit" action:nil keyEquivalent:@""];
  NSMenu * editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
  [editMenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
  [editMenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
  [editMenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
  editItem.submenu = editMenu;

  NSMenuItem * boardItem = [bar addItemWithTitle:@"Board" action:nil keyEquivalent:@""];
  NSMenu * boardMenu = [[NSMenu alloc] initWithTitle:@"Board"];
  [boardMenu addItemWithTitle:@"Apps…" action:@selector(showLauncher:) keyEquivalent:@"l"];
  [boardMenu addItem:[NSMenuItem separatorItem]];
  [boardMenu addItemWithTitle:@"Reset" action:@selector(resetBoard:) keyEquivalent:@"R"];
  [boardMenu addItemWithTitle:@"Power Off" action:@selector(stopBoard:) keyEquivalent:@"."];
  [boardMenu addItem:[NSMenuItem separatorItem]];
  [boardMenu addItemWithTitle:@"Release Mouse" action:@selector(releaseMouse:) keyEquivalent:@""];
  [boardMenu addItemWithTitle:@"Save Screenshot…" action:@selector(saveScreenshot:) keyEquivalent:@"s"];
  [boardMenu addItem:[NSMenuItem separatorItem]];
  [boardMenu addItemWithTitle:@"Open SD Card Folder" action:@selector(openSDFolder:) keyEquivalent:@""];
  [boardMenu addItemWithTitle:@"Open Settings Folder (NVS, SPIFFS)" action:@selector(openDataFolder:) keyEquivalent:@""];
  boardItem.submenu = boardMenu;

  NSMenuItem * viewItem = [bar addItemWithTitle:@"View" action:nil keyEquivalent:@""];
  NSMenu * viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
  [viewMenu addItemWithTitle:@"Serial Console" action:@selector(showConsole:) keyEquivalent:@"k"];
  [viewMenu addItem:[NSMenuItem separatorItem]];
  [viewMenu addItemWithTitle:@"640 x 480" action:@selector(actualSize:) keyEquivalent:@"1"];
  [viewMenu addItemWithTitle:@"960 x 720" action:@selector(doubleSize:) keyEquivalent:@"2"];
  [viewMenu addItemWithTitle:@"Sharp Pixels" action:@selector(toggleSharpPixels:) keyEquivalent:@""];
  NSMenuItem * fs = [viewMenu addItemWithTitle:@"Enter Full Screen" action:@selector(toggleFullScreen:) keyEquivalent:@"f"];
  fs.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
  viewItem.submenu = viewMenu;

  NSMenuItem * winItem = [bar addItemWithTitle:@"Window" action:nil keyEquivalent:@""];
  NSMenu * winMenu = [[NSMenu alloc] initWithTitle:@"Window"];
  [winMenu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
  [winMenu addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
  winItem.submenu = winMenu;
  NSApp.windowsMenu = winMenu;

  NSApp.mainMenu = bar;
}

@end


int main(int argc, char const * argv[])
{
  // a board writing to a closed console pipe must not kill the app
  signal(SIGPIPE, SIG_IGN);
  @autoreleasepool {
    NSApplication * app = [NSApplication sharedApplication];
    app.activationPolicy = NSApplicationActivationPolicyRegular;
    AppDelegate * delegate = [AppDelegate new];
    app.delegate = delegate;
    [app run];
  }
  return 0;
}
