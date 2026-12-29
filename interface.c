/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "interface.h"
#include "devices.h"
#include <glib/gi18n.h>

void report(App *app, const char *message)
{
    gtk_label_set_text(app->status, message);
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *time = g_date_time_format(now, "%H:%M:%S");
    g_autofree char *line = g_strdup_printf("%s   %s\n", time, message);
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(app->details);
    GtkTextIter start, end;
    gtk_text_buffer_get_start_iter(buffer, &start);
    gtk_text_buffer_insert(buffer, &start, line, -1);
    if (gtk_text_buffer_get_line_count(buffer) > 200) {
        gtk_text_buffer_get_iter_at_line(buffer, &start, 199);
        gtk_text_buffer_get_end_iter(buffer, &end);
        gtk_text_buffer_delete(buffer, &start, &end);
    }
    gtk_text_buffer_get_start_iter(buffer, &start);
    gtk_text_view_scroll_to_iter(app->details, &start, 0, TRUE, 0, 0);
}

static const char *const *choices(Field field)
{
    switch (field) {
    case INPUT: return inputs;
    case FORMAT: return formats;
    case CHANNELS: return channels;
    default: return NULL;
    }
}

static void fill_fields(App *app, GStrv values)
{
    for (int i = 0; i < N_FIELDS; i++) {
        GtkWidget *widget = app->fields[i];
        const char *const *options = choices(i);
        if (options) {
            for (int j = 0; options[j]; j++)
                if (g_str_equal(values[i], options[j]))
                    gtk_drop_down_set_selected(GTK_DROP_DOWN(widget), j);
        } else if (GTK_IS_CHECK_BUTTON(widget)) {
            gtk_check_button_set_active(GTK_CHECK_BUTTON(widget),
                g_str_equal(values[i], i == PUBLIC ? "yes" : "1"));
        } else {
            gtk_editable_set_text(GTK_EDITABLE(widget), values[i]);
        }
    }
}

GStrv read_fields(App *app)
{
    GStrv values = g_new0(char *, N_FIELDS + 1);
    for (int i = 0; i < N_FIELDS; i++) {
        GtkWidget *widget = app->fields[i];
        const char *const *options = choices(i);
        const char *text;
        if (options) {
            text = options[gtk_drop_down_get_selected(GTK_DROP_DOWN(widget))];
        } else if (GTK_IS_CHECK_BUTTON(widget)) {
            gboolean active = gtk_check_button_get_active(GTK_CHECK_BUTTON(widget));
            text = i == PUBLIC ? (active ? "yes" : "no") : (active ? "1" : "0");
        } else {
            text = gtk_editable_get_text(GTK_EDITABLE(widget));
        }
        values[i] = g_strdup(text);
    }
    return values;
}

enum { OPEN_PROFILE = N_FIELDS, SAVE_PROFILE };

static void selected_file(GObject *source, GAsyncResult *result, gpointer data)
{
    App *app = data;
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    int action = GPOINTER_TO_INT(g_object_get_data(source, "action"));
    g_autoptr(GError) error = NULL;
    g_autoptr(GFile) file = action == OPEN_PROFILE
        ? gtk_file_dialog_open_finish(dialog, result, &error)
        : gtk_file_dialog_save_finish(dialog, result, &error);
    if (!file) {
        if (!g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
            report(app, error->message);
    } else if (action == OPEN_PROFILE) {
        g_auto(GStrv) values = config_load(file, &error);
        if (values)
            fill_fields(app, values);
        report(app, values ? _("Configuration loaded") : error->message);
    } else if (action == SAVE_PROFILE) {
        g_auto(GStrv) values = read_fields(app);
        gboolean ok = config_save(values, file, &error);
        report(app, ok ? _("Configuration saved") : error->message);
    } else {
        g_autofree char *path = g_file_get_path(file);
        if (path)
            gtk_editable_set_text(GTK_EDITABLE(app->fields[action]), path);
        else
            report(app, _("Choose a local file."));
    }
}

static void choose_file(GtkButton *button, gpointer data)
{
    App *app = data;
    gpointer action = g_object_get_data(G_OBJECT(button), "action");
    g_autoptr(GtkFileDialog) dialog = gtk_file_dialog_new();
    g_object_set_data(G_OBJECT(dialog), "action", action);
    if (GPOINTER_TO_INT(action) == OPEN_PROFILE) {
        gtk_file_dialog_open(dialog, app->window, NULL, selected_file, app);
    } else {
        if (GPOINTER_TO_INT(action) == SAVE_PROFILE)
            gtk_file_dialog_set_initial_name(dialog, "theorur.cfg");
        gtk_file_dialog_save(dialog, app->window, NULL, selected_file, app);
    }
}

static GtkWidget *file_button(App *app, int action, const char *icon, const char *tip)
{
    GtkWidget *button = gtk_button_new_from_icon_name(icon);
    gtk_widget_set_tooltip_text(button, tip);
    g_object_set_data(G_OBJECT(button), "action", GINT_TO_POINTER(action));
    g_signal_connect(button, "clicked", G_CALLBACK(choose_file), app);
    return button;
}

static void about(App *app)
{
    const char *authors[] = { "Rafael Diniz", NULL };
    gtk_show_about_dialog(app->window, "program-name", "Theorur",
        "version", VERSION, "authors", authors, "license-type", GTK_LICENSE_GPL_3_0,
        "website", "https://github.com/rafael2k/theorur",
        "logo-icon-name", "camera-video", NULL);
}

static void close_response(GObject *source, GAsyncResult *result, gpointer data)
{
    App *app = data;
    int response = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, NULL);
    if (response == 1) {
        gtk_window_minimize(app->window);
    } else if (response == 2) {
        app->quitting = TRUE;
        stop_stream(app);
    }
}

static gboolean close_window(GtkWindow *window, gpointer data)
{
    App *app = data;
    if (!stream_active(&app->stream))
        return FALSE;
    if (!app->quitting) {
        const char *buttons[] = { _("Cancel"), _("Minimize"), _("Stop and quit"), NULL };
        g_autoptr(GtkAlertDialog) dialog = gtk_alert_dialog_new("%s", _("Stop the stream?"));
        gtk_alert_dialog_set_buttons(dialog, buttons);
        gtk_alert_dialog_set_cancel_button(dialog, 0);
        gtk_alert_dialog_choose(dialog, window, NULL, close_response, app);
    }
    return TRUE;
}

static GtkGrid *page(App *app, const char *name, const char *title)
{
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_top(grid, 8);
    gtk_stack_add_titled(GTK_STACK(app->settings), grid, name, title);
    return GTK_GRID(grid);
}

static void scan_devices(GTask *task, gpointer source G_GNUC_UNUSED,
                         gpointer data, GCancellable *cancel G_GNUC_UNUSED)
{
    GHashTable *devices = capture_devices(GPOINTER_TO_INT(data));
    g_task_return_pointer(task, devices, (GDestroyNotify)g_hash_table_unref);
}

static void select_value(GtkButton *button, GtkEditable *entry)
{
    gtk_editable_set_text(entry, g_object_get_data(G_OBJECT(button), "value"));
    GtkWidget *popup = gtk_widget_get_ancestor(GTK_WIDGET(button), GTK_TYPE_POPOVER);
    gtk_popover_popdown(GTK_POPOVER(popup));
}

static void add_device(GtkBox *list, GtkEditable *entry, const char *id, const char *name)
{
    GtkWidget *button = gtk_button_new();
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *label = gtk_label_new(name);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(row), label);
    if (!g_str_equal(id, "default") && !g_str_equal(id, name)) {
        GtkWidget *path = gtk_label_new(id);
        gtk_label_set_xalign(GTK_LABEL(path), 0);
        gtk_label_set_ellipsize(GTK_LABEL(path), PANGO_ELLIPSIZE_MIDDLE);
        gtk_widget_add_css_class(path, "dim-label");
        gtk_box_append(GTK_BOX(row), path);
    }
    gtk_button_set_child(GTK_BUTTON(button), row);
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_set_tooltip_text(button, id);
    g_object_set_data_full(G_OBJECT(button), "value", g_strdup(id), g_free);
    g_signal_connect_object(button, "clicked", G_CALLBACK(select_value), entry, 0);
    gtk_box_append(list, button);
}

static void devices_ready(GObject *source, GAsyncResult *result, gpointer data)
{
    g_autoptr(GtkBox) list = data;
    g_autoptr(GHashTable) devices = g_task_propagate_pointer(G_TASK(result), NULL);
    if (!gtk_widget_get_root(GTK_WIDGET(list)))
        return;
    gtk_box_remove(list, gtk_widget_get_first_child(GTK_WIDGET(list)));
    DeviceType type = GPOINTER_TO_INT(g_task_get_task_data(G_TASK(result)));
    if (type != DEVICE_VIDEO) {
        add_device(list, GTK_EDITABLE(source), "default", _("System default"));
        g_hash_table_remove(devices, "default");
    }
    g_autoptr(GList) ids = g_hash_table_get_keys(devices);
    ids = g_list_sort(ids, (GCompareFunc)g_strcmp0);
    for (GList *item = ids; item; item = item->next)
        add_device(list, GTK_EDITABLE(source), item->data, g_hash_table_lookup(devices, item->data));
    if (!ids)
        gtk_box_append(list, gtk_label_new(_("No devices detected. Enter a device ID manually.")));
}

/* Refresh on every open. Each scan owns a separate list, so an old result
 * cannot replace the choices after the user switches audio backends. */
static void show_devices(GtkPopover *popup, GtkWidget *entry)
{
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(scroll, 360, -1);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 300);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
    GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_box_append(GTK_BOX(list), gtk_label_new(_("Finding devices…")));
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
    gtk_popover_set_child(popup, scroll);
    g_autoptr(GTask) task = g_task_new(entry, NULL, devices_ready, g_object_ref(list));
    g_task_set_task_data(task, g_object_get_data(G_OBJECT(entry), "device-type"), NULL);
    g_task_run_in_thread(task, scan_devices);
}

static void show_rates(GtkPopover *popup, App *app)
{
    GtkWidget *entry = app->fields[SAMPLE_RATE];
    const char *bitrate = gtk_editable_get_text(GTK_EDITABLE(app->fields[AUDIO_BITRATE]));
    guint64 kbps;
    gboolean known = g_ascii_string_to_unsigned(bitrate, 10, 8, 250, &kbps, NULL);
    guint index = gtk_drop_down_get_selected(GTK_DROP_DOWN(app->fields[CHANNELS]));
    int count = channels[index][0] - '0';
    const char *format = formats[gtk_drop_down_get_selected(GTK_DROP_DOWN(app->fields[FORMAT]))];
    GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (int i = 0; sample_rates[i]; i++) {
        int rate = sample_rates[i];
        char *value = g_strdup_printf("%d", rate);
        g_autofree char *label = g_strdup_printf("%d Hz", rate);
        GtkWidget *button = gtk_button_new_with_label(label);
        gtk_widget_add_css_class(button, "flat");
        if ((known || g_str_equal(format, FORMAT_AV1)) &&
            !audio_rate_supported(format, count, rate, known ? kbps : 0)) {
            gtk_widget_set_sensitive(button, FALSE);
            gtk_widget_set_tooltip_text(button, _("Unavailable for these audio settings"));
        }
        g_object_set_data_full(G_OBJECT(button), "value", value, g_free);
        g_signal_connect_object(button, "clicked", G_CALLBACK(select_value), entry, 0);
        gtk_box_append(GTK_BOX(list), button);
    }
    gtk_popover_set_child(popup, list);
}

static GtkWidget *entry_picker(App *app, GtkWidget *entry, Field id)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(box, "linked");
    gtk_box_append(GTK_BOX(box), entry);
    GtkWidget *arrow = gtk_menu_button_new();
    GtkWidget *popup = gtk_popover_new();
    gtk_widget_set_halign(popup, GTK_ALIGN_END);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(arrow), popup);
    if (id == SAMPLE_RATE) {
        gtk_entry_set_input_purpose(GTK_ENTRY(entry), GTK_INPUT_PURPOSE_DIGITS);
        gtk_widget_set_tooltip_text(arrow, _("Select audio sample rate"));
        g_signal_connect(popup, "show", G_CALLBACK(show_rates), app);
    } else {
        gtk_widget_set_tooltip_text(arrow, id == VIDEO_DEVICE
            ? _("Select video device") : _("Select audio device"));
        g_signal_connect_object(popup, "show", G_CALLBACK(show_devices), entry, 0);
    }
    gtk_box_append(GTK_BOX(box), arrow);
    return box;
}

static void field(App *app, GtkGrid *grid, int row, Field id, const char *label)
{
    GtkWidget *widget;
    const char *const *options = choices(id);
    if (id == PUBLIC || id == USE_TLS || id == PREVIEW || id == RECONNECT || id == ADD_DATE) {
        widget = gtk_check_button_new_with_label(label);
        gtk_grid_attach(grid, widget, 0, row, 3, 1);
    } else {
        if (id == INPUT) {
            /* Keep legacy profile values separate from the displayed names. */
            g_autoptr(GtkStringList) names = gtk_string_list_new(NULL);
            for (int i = 0; inputs[i]; i++) {
                const char *name = inputs[i];
                if (g_str_equal(name, INPUT_ALSA))
                    name = "V4L2 + ALSA";
                else if (g_str_equal(name, INPUT_PULSE))
                    name = "V4L2 + PulseAudio";
                gtk_string_list_append(names, name);
            }
            widget = gtk_drop_down_new(G_LIST_MODEL(g_steal_pointer(&names)), NULL);
        } else if (options) {
            widget = gtk_drop_down_new_from_strings(options);
        } else if (id == PASSWORD) {
            widget = gtk_password_entry_new();
            gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(widget), TRUE);
        } else
            widget = gtk_entry_new();
        GtkWidget *caption = gtk_label_new(label);
        gtk_label_set_xalign(GTK_LABEL(caption), 0);
        gtk_label_set_mnemonic_widget(GTK_LABEL(caption), widget);
        gtk_widget_set_hexpand(widget, TRUE);
        gtk_grid_attach(grid, caption, 0, row, 1, 1);
        GtkWidget *control = id == VIDEO_DEVICE || id == AUDIO_DEVICE || id == SAMPLE_RATE
            ? entry_picker(app, widget, id) : widget;
        gtk_grid_attach(grid, control, 1, row, 1, 1);
        if (id == RAW_FILE || id == ENCODED_FILE)
            gtk_grid_attach(grid, file_button(app, id, "folder-open-symbolic",
                                              _("Choose recording file")), 2, row, 1, 1);
    }
    app->fields[id] = widget;
}

static void input_changed(App *app)
{
    guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(app->fields[INPUT]));
    const char *input = inputs[selected];
    gboolean v4l = g_str_has_prefix(input, "V4L2");
    GtkWidget *audio = app->fields[AUDIO_DEVICE];
    gtk_widget_set_sensitive(gtk_widget_get_parent(app->fields[VIDEO_DEVICE]), v4l);
    gtk_widget_set_sensitive(gtk_widget_get_parent(audio), v4l);
    if (!v4l)
        return;

    DeviceType type = g_str_equal(input, INPUT_OSS) ? DEVICE_OSS :
                      g_str_equal(input, INPUT_PULSE) ? DEVICE_PULSE : DEVICE_ALSA;
    if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(audio), "device-type")) != (int)type) {
        g_object_set_data(G_OBJECT(audio), "device-type", GINT_TO_POINTER(type));
        gtk_editable_set_text(GTK_EDITABLE(audio), "default");
    }
}

static void setup_pages(App *app)
{
    GtkGrid *grid = page(app, "server", _("Icecast"));
    field(app, grid, 0, SERVER, _("Server"));
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->fields[SERVER]), _("Leave blank for local use"));
    field(app, grid, 1, PORT, _("Port"));
    field(app, grid, 2, MOUNTPOINT, _("Mount point"));
    field(app, grid, 3, USERNAME, _("Source username"));
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->fields[USERNAME]), "source");
    field(app, grid, 4, PASSWORD, _("Source password"));
    field(app, grid, 5, USE_TLS, _("Use TLS (HTTPS)"));
    gtk_widget_set_tooltip_text(app->fields[USE_TLS],
        _("Use the server’s TLS port and a hostname matching its certificate."));
    field(app, grid, 6, RECONNECT, _("Reconnect automatically"));
    GtkWidget *hint = gtk_label_new(_("Saved profiles include the password in plain text."));
    gtk_widget_add_css_class(hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_grid_attach(grid, hint, 0, 7, 2, 1);

    grid = page(app, "capture", _("Capture"));
    field(app, grid, 0, INPUT, _("Input"));
    field(app, grid, 1, VIDEO_DEVICE, _("Video device"));
    field(app, grid, 2, AUDIO_DEVICE, _("Audio device"));
    field(app, grid, 3, SIZE, _("Video size"));
    field(app, grid, 4, FPS, _("Frames per second"));
    field(app, grid, 5, CHANNELS, _("Audio channels"));
    field(app, grid, 6, PREVIEW, _("Show preview"));
    g_signal_connect_swapped(app->fields[INPUT], "notify::selected", G_CALLBACK(input_changed), app);

    grid = page(app, "output", _("Output"));
    field(app, grid, 0, FORMAT, _("Format"));
    field(app, grid, 1, VIDEO_BITRATE, _("Video (kbit/s)"));
    field(app, grid, 2, AUDIO_BITRATE, _("Audio (kbit/s)"));
    field(app, grid, 3, SAMPLE_RATE, _("Audio sample rate (Hz)"));
    field(app, grid, 4, ENCODED_FILE, _("Recording"));
    field(app, grid, 5, RAW_FILE, _("Raw video (I420)"));
    field(app, grid, 6, ADD_DATE, _("Add date and time to filenames"));

    grid = page(app, "directory", _("Directory"));
    field(app, grid, 0, STREAM_NAME, _("Stream name"));
    field(app, grid, 1, DESCRIPTION, _("Description"));
    field(app, grid, 2, GENRE, _("Genre"));
    field(app, grid, 3, URL, _("Website"));
    field(app, grid, 4, PUBLIC, _("List in the public directory"));
}

void show_window(GtkApplication *application, App *app)
{
    if (app->window) {
        gtk_window_present(app->window);
        return;
    }
    app->window = GTK_WINDOW(gtk_application_window_new(application));
    gtk_window_set_title(app->window, "Theorur");
    gtk_window_set_default_size(app->window, 540, 600);
    g_signal_connect(app->window, "close-request", G_CALLBACK(close_window), app);
    GtkWidget *header = gtk_header_bar_new();
    gtk_window_set_titlebar(app->window, header);
    app->open = file_button(app, OPEN_PROFILE, "document-open-symbolic", _("Open configuration"));
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), app->open);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header),
        file_button(app, SAVE_PROFILE, "document-save-as-symbolic", _("Save configuration")));
    GtkWidget *info = gtk_button_new_from_icon_name("help-about-symbolic");
    gtk_widget_set_tooltip_text(info, _("About Theorur"));
    g_signal_connect_swapped(info, "clicked", G_CALLBACK(about), app);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), info);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 20);
    gtk_widget_set_margin_end(box, 20);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_window_set_child(app->window, box);
    app->settings = gtk_stack_new();
    GtkWidget *switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(app->settings));
    gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), switcher);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->settings);
    gtk_box_append(GTK_BOX(box), scroll);
    setup_pages(app);
    g_auto(GStrv) defaults = config_new();
    fill_fields(app, defaults);
    input_changed(app);

    GtkWidget *expander = gtk_expander_new(_("Details"));
    GtkWidget *log = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(log), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(log), GTK_WRAP_WORD_CHAR);
    app->details = GTK_TEXT_VIEW(log);
    GtkWidget *history = gtk_scrolled_window_new();
    gtk_widget_set_size_request(history, -1, 110);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(history), log);
    gtk_expander_set_child(GTK_EXPANDER(expander), history);
    gtk_box_append(GTK_BOX(box), expander);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app->status = GTK_LABEL(gtk_label_new(_("Ready")));
    gtk_label_set_wrap(app->status, TRUE);
    gtk_label_set_wrap_mode(app->status, PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(app->status, 0);
    gtk_widget_set_hexpand(GTK_WIDGET(app->status), TRUE);
    gtk_box_append(GTK_BOX(bar), GTK_WIDGET(app->status));
    app->start = gtk_button_new_with_label(_("Start"));
    app->stop = gtk_button_new_with_label(_("Stop"));
    gtk_widget_add_css_class(app->start, "suggested-action");
    gtk_widget_set_sensitive(app->stop, FALSE);
    gtk_box_append(GTK_BOX(bar), app->stop);
    gtk_box_append(GTK_BOX(bar), app->start);
    gtk_box_append(GTK_BOX(box), bar);
    g_signal_connect_swapped(app->start, "clicked", G_CALLBACK(start_stream), app);
    g_signal_connect_swapped(app->stop, "clicked", G_CALLBACK(stop_stream), app);
    gtk_window_present(app->window);
}
