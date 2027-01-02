#pragma once
// The trip guard in the window (trip_guard.h): a strip along the bottom, hidden while sound passes, that says what muted
// the output and holds the Clear button. AppKit over whichever window is built, not part of GUI 3's page: the way back
// from a mute must work with any page, and with a page that has stopped answering.
#import <AppKit/AppKit.h>
#include <objc/runtime.h>

#include <cstdio>

#include "preview_gui.h"

namespace preview {

class TripBanner {
 public:
  static constexpr int kHeight = 44;

  TripBanner(void* plugin, int width) : plugin_(plugin) {
    target_ = [[target_class() alloc] init];
    object_setInstanceVariable(target_, "plugin", plugin);
    view_ = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, width, kHeight)];
    view_.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    view_.wantsLayer = YES;   // above a web view, only a layer-backed sibling draws
    view_.layer.backgroundColor = [NSColor colorWithSRGBRed:0.55 green:0.08 blue:0.10 alpha:1].CGColor;
    view_.hidden = YES;
    text_ = [NSTextField labelWithString:@""];
    text_.frame = NSMakeRect(16, 12, width - 16 - 330, 20);
    text_.font = [NSFont boldSystemFontOfSize:13];
    text_.textColor = NSColor.whiteColor;
    text_.lineBreakMode = NSLineBreakByTruncatingTail;
    [view_ addSubview:text_];
    on_preset_ = [NSButton checkboxWithTitle:@"Loading a preset clears it" target:target_ action:@selector(clearOnPreset:)];
    on_preset_.frame = NSMakeRect(width - 320, 11, 200, 22);
    [view_ addSubview:on_preset_];
    NSButton* clear = [NSButton buttonWithTitle:@"Clear" target:target_ action:@selector(clearTrip:)];
    clear.frame = NSMakeRect(width - 106, 7, 90, 30);
    [view_ addSubview:clear];
  }
  ~TripBanner() {
    [view_ removeFromSuperview];
    [view_ release];
    [target_ release];
  }
  TripBanner(const TripBanner&) = delete;
  TripBanner& operator=(const TripBanner&) = delete;

  void attach(NSView* parent) { [parent addSubview:view_ positioned:NSWindowAbove relativeTo:nil]; }
  void tick() {
    const char* why = trip_text(plugin_);
    view_.hidden = !*why;
    if (!*why) return;
    NSString* line = [NSString stringWithFormat:@"Output muted: %s", why];
    if (![text_.stringValue isEqualToString:line]) text_.stringValue = line;
    on_preset_.state = trip_clear_on_preset(plugin_) ? NSControlStateValueOn : NSControlStateValueOff;
  }

 private:
  static void* plugin_of(id target) {
    void* out = nullptr;
    object_getInstanceVariable(target, "plugin", &out);
    return out;
  }
  // Named for this image's address, as preview_gui.mm's target is and for its reason: two formats in one process.
  static Class target_class() {
    static Class cls = [] {
      static char here;
      char name[64];
      std::snprintf(name, sizeof name, "HordeTripBannerTarget_%p", (void*)&here);
      Class c = objc_allocateClassPair([NSObject class], name, 0);
      class_addIvar(c, "plugin", sizeof(void*), 3, "^v");
      class_addMethod(c, @selector(clearTrip:), (IMP) + [](id self, SEL, id) { trip_clear(plugin_of(self)); }, "v@:@");
      class_addMethod(c, @selector(clearOnPreset:),
                      (IMP) + [](id self, SEL, id sender) { trip_set_clear_on_preset(plugin_of(self), [sender state] == NSControlStateValueOn); }, "v@:@");
      objc_registerClassPair(c);
      return c;
    }();
    return cls;
  }
  void* plugin_;
  id target_ = nil;
  NSView* view_ = nil;
  NSTextField* text_ = nil;
  NSButton* on_preset_ = nil;
};

}  // namespace preview
