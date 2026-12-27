#include "desktop_setup.hpp"
#include <gtk/gtk.h>

#include <algorithm>
#include <cstdio>

namespace id4::setup {
namespace {

struct Window {
    Setup& setup;
    GtkWidget* window;
    GtkWidget* view;
    double scale = 1;
    Button pressed = Button::inactive;

    void choose(bool folder) {
        auto* dialog = gtk_file_chooser_native_new(
            folder ? "Choose a POWERDS folder" : "Choose Mission Disks or an HD recipe",
            GTK_WINDOW(window), folder ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN,
            "Select", "Cancel");
        auto* chooser = GTK_FILE_CHOOSER(dialog);
        gtk_file_chooser_set_local_only(chooser, TRUE);
        gtk_file_chooser_set_select_multiple(chooser, !folder);
        if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
            std::vector<fs::path> paths;
            auto* items = gtk_file_chooser_get_filenames(chooser);
            for (auto* it = items; it; it = it->next)
                paths.emplace_back(static_cast<const char*>(it->data));
            g_slist_free_full(items, g_free);
            setup.select(std::move(paths));
        }
        g_object_unref(dialog);
    }

    void activate(Button b) {
        if (!setup.enabled(b)) return;
        setup.press(b);
        if (b == Button::folder || b == Button::files) choose(b == Button::folder);
    }

    void paint(cairo_t* cr) {
        const auto& frame = setup.panel();
        cairo_save(cr);
        cairo_scale(cr, scale, scale);
        // Cairo reads this surface until the next source is selected.
        auto* data = reinterpret_cast<unsigned char*>(const_cast<uint32_t*>(frame.pixels.data()));
        auto* bg = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_RGB24, panelWidth, panelHeight, panelWidth*4);
        cairo_set_source_surface(cr, bg, 0, 0);
        cairo_paint(cr);
        cairo_set_source_rgb(cr, 0, 0, 0);
        cairo_surface_destroy(bg);
        auto* layout = pango_cairo_create_layout(cr);
        auto* font = pango_font_description_new();
        for (const auto& label : frame.labels) {
            const auto& r = label.bounds;
            pango_font_description_set_family(font, label.mono ? "DejaVu Sans Mono" : "DejaVu Sans");
            pango_font_description_set_weight(font, label.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
            pango_font_description_set_absolute_size(font, label.size * PANGO_SCALE);
            pango_layout_set_font_description(layout, font);
            pango_layout_set_width(layout, r.w * PANGO_SCALE);
            pango_layout_set_height(layout, r.h * PANGO_SCALE);
            pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
            pango_layout_set_alignment(layout, label.center ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT);
            pango_layout_set_text(layout, label.text.c_str(), -1);
            int height = 0;
            pango_layout_get_pixel_size(layout, nullptr, &height);
            cairo_set_source_rgb(cr, (label.rgb>>16)/255., ((label.rgb>>8)&255)/255., (label.rgb&255)/255.);
            cairo_move_to(cr, r.x, r.y+(r.h-height)/2);
            pango_cairo_show_layout(cr, layout);
        }
        pango_font_description_free(font);
        g_object_unref(layout);
        cairo_restore(cr);
    }
};

gboolean keyPress(GtkWidget*, GdkEventKey* e, gpointer data) {
    auto& w = *static_cast<Window*>(data);
    switch (gdk_keyval_to_lower(e->keyval)) {
    case GDK_KEY_Escape: w.setup.cancel(); break;
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab: w.setup.focusNext(e->state & GDK_SHIFT_MASK); break;
    case GDK_KEY_space:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_Return:
        w.activate(w.setup.focused() == Button::inactive ? Button::prepare : w.setup.focused());
        break;
    case GDK_KEY_t: w.activate(Button::picture); break;
    case GDK_KEY_s: w.activate(Button::sound); break;
    case GDK_KEY_f: w.activate(Button::folder); break;
    case GDK_KEY_o: w.activate(Button::files); break;
    case GDK_KEY_v:
        if ((e->state & GDK_CONTROL_MASK) && w.setup.enabled(Button::files)) {
            auto* path = gtk_clipboard_wait_for_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
            if (path) w.setup.paste(path);
            g_free(path);
        }
        break;
    default: return FALSE;
    }
    return TRUE;
}

void receiveFiles(GtkWidget*, GdkDragContext* context, gint, gint, GtkSelectionData* selection,
                  guint, guint time, gpointer data) {
    auto& w = *static_cast<Window*>(data);
    auto** uris = gtk_selection_data_get_uris(selection);
    std::vector<fs::path> paths;
    if (uris) {
        for (size_t i = 0; uris[i]; ++i) {
            gchar* host = nullptr;
            auto* name = g_filename_from_uri(uris[i], &host, nullptr);
            if (name && (!host || g_str_equal(host, "localhost"))) paths.emplace_back(name);
            g_free(name);
            g_free(host);
        }
        g_strfreev(uris);
    }
    gtk_drag_finish(context, !paths.empty(), FALSE, time);
    w.setup.select(std::move(paths));
}

} // namespace

bool showSetup(Setup& setup) {
    if (!gtk_init_check(nullptr, nullptr)) {
        std::fprintf(stderr, "Cannot open setup. Use id4_headless --install for offline setup without a display.\n");
        return false;
    }
    Window w{setup, gtk_window_new(GTK_WINDOW_TOPLEVEL), gtk_drawing_area_new()};
    auto* display = gdk_display_get_default();
    auto* monitor = gdk_display_get_primary_monitor(display);
    if (!monitor) monitor = gdk_display_get_monitor(display, 0);
    if (monitor) {
        GdkRectangle area{};
        gdk_monitor_get_workarea(monitor, &area);
        w.scale = std::clamp(std::min((area.width-16.)/panelWidth, (area.height-64.)/panelHeight), .5, 1.);
    }
    gtk_window_set_title(GTK_WINDOW(w.window), "OpenID4MissionDisks — Mission Disk setup");
    gtk_window_set_resizable(GTK_WINDOW(w.window), FALSE);
    gtk_widget_set_size_request(w.view, int(panelWidth*w.scale+.5), int(panelHeight*w.scale+.5));
    gtk_container_add(GTK_CONTAINER(w.window), w.view);
    gtk_widget_add_events(w.view, GDK_POINTER_MOTION_MASK | GDK_BUTTON_PRESS_MASK |
                         GDK_BUTTON_RELEASE_MASK | GDK_LEAVE_NOTIFY_MASK);
    gtk_drag_dest_set(w.view, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(w.view);
    g_signal_connect(w.view, "drag-data-received", G_CALLBACK(receiveFiles), &w);
    g_signal_connect(w.window, "key-press-event", G_CALLBACK(keyPress), &w);
    g_signal_connect(w.window, "delete-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, Window* p) -> gboolean {
        p->setup.cancel();
        return TRUE;
    }), &w);
    g_signal_connect(w.view, "draw", G_CALLBACK(+[](GtkWidget*, cairo_t* cr, Window* p) -> gboolean {
        p->paint(cr);
        return TRUE;
    }), &w);
    g_signal_connect(w.view, "motion-notify-event", G_CALLBACK(+[](GtkWidget*, GdkEventMotion* e, Window* p) -> gboolean {
        p->setup.hover(int(e->x/p->scale), int(e->y/p->scale));
        return TRUE;
    }), &w);
    g_signal_connect(w.view, "leave-notify-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, Window* p) -> gboolean {
        p->setup.hover(-1,-1);
        return TRUE;
    }), &w);
    g_signal_connect(w.view, "button-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventButton* e, Window* p) -> gboolean {
        if (e->button == 1) p->pressed = p->setup.at(int(e->x/p->scale), int(e->y/p->scale));
        return TRUE;
    }), &w);
    g_signal_connect(w.view, "button-release-event", G_CALLBACK(+[](GtkWidget*, GdkEventButton* e, Window* p) -> gboolean {
        if (e->button == 1 && p->pressed == p->setup.at(int(e->x/p->scale), int(e->y/p->scale)))
            p->activate(p->pressed);
        p->pressed = Button::inactive;
        return TRUE;
    }), &w);
    setup.redraw();
    gtk_widget_show_all(w.window);
    g_timeout_add(25, [](gpointer data) -> gboolean {
        auto& window = *static_cast<Window*>(data);
        window.setup.poll();
        if (window.setup.done()) {
            gtk_main_quit();
            return G_SOURCE_REMOVE;
        }
        if (window.setup.redraw()) gtk_widget_queue_draw(window.view);
        return G_SOURCE_CONTINUE;
    }, &w);
    gtk_main();
    gtk_widget_destroy(w.window);
    // SDL runs its own event loop and uses a separate display connection.
    // Flush GTK's final unmap before entering or restoring the player.
    gdk_display_sync(display);
    return true;
}

} // namespace id4::setup
