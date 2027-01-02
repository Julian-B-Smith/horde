// The page's table controls on the real plug-in's real window (table_page.cpp): run by hand on a wavetable build
// (preview-table-window), beside gui_shot, whose host and page helpers it uses. The window is never put on screen.
//   table_window <clap> <out.png>
// It turns the page to Osc 1, reads what the viewer is bound to, picks a table and drags the position through the same
// calls the page's own controls make, and checks what the plug-in, the host and the page each hold afterwards.
#define main gui_shot_main
#include "gui_shot.mm"
#undef main

int main(int argc, char** argv) {
  if (argc != 3) { std::printf("usage: table_window <clap> <out.png>\n"); return 2; }
  @autoreleasepool {
    [NSApplication sharedApplication];
    std::string binary = argv[1];
    const std::string name = binary.substr(binary.rfind('/') + 1);
    binary += "/Contents/MacOS/" + name.substr(0, name.rfind('.'));
    void* library = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library) { std::printf("dlopen: %s\n", dlerror()); return 1; }
    const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"));
    entry->init(argv[1]);
    const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin_t* plugin = factory->create_plugin(factory, &kHost, factory->get_plugin_descriptor(factory, 0)->id);
    plugin->init(plugin);
    plugin->activate(plugin, 44100, 1, 512);
    plugin->start_processing(plugin);
    const auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    const auto* gui = static_cast<const clap_plugin_gui_t*>(plugin->get_extension(plugin, CLAP_EXT_GUI));
    gui->create(plugin, CLAP_WINDOW_API_COCOA, false);
    std::uint32_t w = 0, h = 0;
    gui->get_size(plugin, &w, &h);
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    clap_window_t parent{};
    parent.api = CLAP_WINDOW_API_COCOA;
    parent.cocoa = window.contentView;
    gui->set_parent(plugin, &parent);
    gui->show(plugin);
    WKWebView* wk = nil;
    for (NSView* sub in window.contentView.subviews)
      if ([sub isKindOfClass:[WKWebView class]]) wk = (WKWebView*)sub;
    const auto turn = [&](double seconds) {   // the host's two threads, taking turns while the page's timer runs
      for (double t = 0; t < seconds; t += 0.05) {
        block(plugin, false);
        if (callback_requested) { callback_requested = false; plugin->on_main_thread(plugin); }
        pump(0.05);
      }
    };
    const auto value = [&](const char* key) { double v = -1; params->get_value(plugin, param_by_name(plugin, params, key), &v); return v; };
    const auto text = [&](const char* key) {
      char out[64] = "?";
      params->value_to_text(plugin, param_by_name(plugin, params, key), value(key), out, sizeof out);
      return std::string(out);
    };
    check(wk && wait_for(wk, "document.readyState === 'complete' && window.GUI3_WT && GUI3_WT.bound", 20), "the page loads and its table viewer is bound to the engine");
    turn(1);
    check(run(wk, "const b = document.querySelector('.bridge-banner'); return String(!!b && b.hidden);") == "true", "the page fits the engine: no mismatch banner");
    const std::string names = run(wk, "return GUI3_WT.bound.tables().map(t => t.name + ' ' + t.frames.length).join(', ');");
    std::printf("     tables on the page: %s\n", names.c_str());
    check(names.find("Vowel 16") != std::string::npos && names.rfind("None 1", 0) == 0, "the engine's tables, by name, and None first");
    const std::string shown = run(wk, "var b = GUI3_WT.bound; return b.tables()[+b.corners(0)[0]].name;");
    check(shown == text("osc1.table"), ("the page shows the table the preset plays: " + shown + ", the host reads " + text("osc1.table")).c_str());

    host_heard.clear();
    run(wk, "GUI3_WT.bound.onTable(0, GUI3_WT.bound.weights(0).indexOf(1), '5'); return 'ok';");
    turn(0.7);
    check(value("osc1.table") == 5 && text("osc1.table") == "FM", ("a pick on the page reaches the parameter: " + text("osc1.table")).c_str());
    const auto heard = [&](const char* key) {
      std::vector<std::uint16_t> out;
      for (const auto& [type, id] : host_heard) if (id == param_by_name(plugin, params, key)) out.push_back(type);
      return out;
    };
    const auto picked = heard("osc1.table");
    check(picked.size() >= 3 && picked.front() == CLAP_EVENT_PARAM_GESTURE_BEGIN && picked.back() == CLAP_EVENT_PARAM_GESTURE_END, "the host hears it as a touch, so Live's Configure can learn it");

    host_heard.clear();
    run(wk, "var b = GUI3_WT.bound; b.begin('x'); b.onParam(0, 'frame', .2); b.onParam(0, 'frame', .625); b.end(); return 'ok';");
    turn(0.7);
    check(std::fabs(value("osc1.tablePos") - 0.625) < 1e-9, "a drag on the viewer reaches the position");
    const auto dragged = heard("osc1.tablePos");
    check(dragged.size() >= 4 && dragged.front() == CLAP_EVENT_PARAM_GESTURE_BEGIN && dragged.back() == CLAP_EVENT_PARAM_GESTURE_END &&
              std::count(dragged.begin(), dragged.end(), CLAP_EVENT_PARAM_GESTURE_BEGIN) == 1, "as one touch, begin to end");
    check(run(wk, "return String(GUI3_WT.bound.read(0, 'frame'));") == "0.625", "and the page reads it back");

    // The page's Unison counts to 9 and the engine's row to 16: seven members on the page are seven in the engine.
    run(wk, "const seq = 1e6; hordeNativeSend(JSON.stringify({ type: 'set', seq, values: { 'osc1.unison': 6 / 8 } })); return 'ok';");
    turn(0.3);
    check(value("osc1.unison") == 6, ("the page's unison of 7 plays 7 members: option " + std::to_string(int(value("osc1.unison")))).c_str());

    // The host moves the row: automation, or Live's own dial.
    {
      clap_event_param_value_t e{};
      e.header = {sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
      e.param_id = param_by_name(plugin, params, "osc1.table");
      e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = 3;
      const clap_input_events_t in{&e.header, [](const clap_input_events_t*) { return 1u; }, [](const clap_input_events_t* q, std::uint32_t) { return static_cast<const clap_event_header_t*>(q->ctx); }};
      const clap_output_events_t out{nullptr, out_push};
      float l[128], r[128];
      float* channels[2] = {l, r};
      clap_audio_buffer_t buffer{};
      buffer.data32 = channels; buffer.channel_count = 2;
      clap_process_t proc{};
      proc.frames_count = 128; proc.audio_outputs = &buffer; proc.audio_outputs_count = 1; proc.in_events = &in; proc.out_events = &out;
      plugin->process(plugin, &proc);
      turn(0.7);
      check(run(wk, "var b = GUI3_WT.bound; return b.tables()[+b.corners(0)[GUI3_WT.bound.weights(0).indexOf(1)]].name;") == "Vowel", "the host's own change shows on the page");
    }
    // The page's own control, clicked: the Osc 1 page, then the corner's tile.
    run(wk, "const t = [...document.querySelectorAll('[role=tab],button,a')].find(e => /^osc ?1$/i.test((e.textContent || '').trim())); if (t) t.click(); return 'ok';");
    turn(1);
    std::printf("     the viewer's line: %s\n", run(wk, "const e = document.querySelector('.wt-block[data-wt=osc1] .wt-tag'); return e ? e.textContent + ' (' + document.querySelector('.wt-block[data-wt=osc1]').getBoundingClientRect().width + ' px wide)' : 'not found';").c_str());
    check(run(wk, "return String(document.querySelector('.wt-block[data-wt=osc1]').getBoundingClientRect().width > 100);") == "true", "the viewer is on the Osc 1 page");
    // The page draws nothing in a window that is not on screen, so its pictures are drawn here by hand: every table, None
    // included, through the viewer and the corner tiles, so a frame the drawing can't take shows as an error now.
    const std::string drew = run(wk, "const b = GUI3_WT.bound, w = Object.values(GUI3_WT.views).find(v => v.osc === 0), c = b.weights(0).indexOf(1); let n = 0; try {"
                                     " for (let id = 0; id <= b.tables().length; ++id) { const last = id === b.tables().length; b.onTable(0, c, String(last ? 3 : id)); const fr = w.frames(), k = fr.length - 1;"
                                     " for (const x of [0, .37, 1]) { w.view.frame({ frames: fr, sel: x * k, f: x * k, phase: .3, t: n }); w.tiles.frame(x * k, { phase: .3, t: n }); n++; } }"
                                     " return 'drew ' + n; } catch (e) { return String(e.stack || e); }");
    check(drew == "drew 33", ("every table draws, None too: " + drew).c_str());
    turn(0.7);
    __block bool done = false;
    [wk takeSnapshotWithConfiguration:nil completionHandler:^(NSImage* image, NSError*) {
      if (image) {
        NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithData:image.TIFFRepresentation];
        [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[NSString stringWithUTF8String:argv[2]] atomically:YES];
      }
      done = true;
    }];
    for (int i = 0; i < 100 && !done; ++i) pump(0.05);
    gui->hide(plugin);
    gui->destroy(plugin);
    pump(0.3);
    plugin->stop_processing(plugin);
    plugin->deactivate(plugin);
    plugin->destroy(plugin);
  }
  std::printf("table window: %s (%d failed)\n", failures ? "RED" : "GREEN", failures);
  return failures ? 1 : 0;
}
