/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "interface.h"
#include <glib/gi18n.h>

void report(App *app, const char *message)
{
    gtk_label_set_text(app->status, message);
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *time = g_date_time_format(now, "%H:%M:%S");
    g_autofree char *line = g_strdup_printf("%s   %s\n", time, message);
    GtkTextIter start, end;
    gtk_text_buffer_get_start_iter(app->details, &start);
    gtk_text_buffer_insert(app->details, &start, line, -1);
    if (gtk_text_buffer_get_line_count(app->details) > 200) {
        gtk_text_buffer_get_iter_at_line(app->details, &start, 199);
        gtk_text_buffer_get_end_iter(app->details, &end);
        gtk_text_buffer_delete(app->details, &start, &end);
    }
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
    if (!app->pipeline && !app->retry)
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

static void field(App *app, GtkGrid *grid, int row, Field id, const char *label)
{
    GtkWidget *widget;
    const char *const *options = choices(id);
    if (id == PUBLIC || id == PREVIEW || id == RECONNECT || id == ADD_DATE) {
        widget = gtk_check_button_new_with_label(label);
        gtk_grid_attach(grid, widget, 0, row, 3, 1);
    } else {
        if (options)
            widget = gtk_drop_down_new_from_strings(options);
        else if (id == PASSWORD) {
            widget = gtk_password_entry_new();
            gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(widget), TRUE);
        } else
            widget = gtk_entry_new();
        GtkWidget *caption = gtk_label_new(label);
        gtk_label_set_xalign(GTK_LABEL(caption), 0);
        gtk_label_set_mnemonic_widget(GTK_LABEL(caption), widget);
        gtk_widget_set_hexpand(widget, TRUE);
        gtk_grid_attach(grid, caption, 0, row, 1, 1);
        gtk_grid_attach(grid, widget, 1, row, 1, 1);
        if (id == RAW_FILE || id == ENCODED_FILE)
            gtk_grid_attach(grid, file_button(app, id, "folder-open-symbolic",
                                              _("Choose recording file")), 2, row, 1, 1);
    }
    app->fields[id] = widget;
}

static void input_changed(App *app)
{
    guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(app->fields[INPUT]));
    gboolean v4l = g_str_has_prefix(inputs[selected], "V4L2");
    gtk_widget_set_sensitive(app->fields[VIDEO_DEVICE], v4l);
    gtk_widget_set_sensitive(app->fields[AUDIO_DEVICE], v4l);
}

static void setup_pages(App *app)
{
    GtkGrid *grid = page(app, "server", _("Icecast"));
    field(app, grid, 0, SERVER, _("Server"));
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->fields[SERVER]), _("Leave blank for local use"));
    field(app, grid, 1, PORT, _("Port"));
    field(app, grid, 2, MOUNTPOINT, _("Mount point"));
    field(app, grid, 3, PASSWORD, _("Source password"));
    field(app, grid, 4, RECONNECT, _("Reconnect automatically"));
    GtkWidget *hint = gtk_label_new(_("Saved profiles include the password in plain text."));
    gtk_widget_add_css_class(hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_grid_attach(grid, hint, 0, 5, 2, 1);

    grid = page(app, "capture", _("Capture"));
    field(app, grid, 0, INPUT, _("Input"));
    field(app, grid, 1, VIDEO_DEVICE, _("Video device"));
    field(app, grid, 2, AUDIO_DEVICE, _("Audio device"));
    field(app, grid, 3, SIZE, _("Video size"));
    field(app, grid, 4, FPS, _("Frames per second"));
    field(app, grid, 5, CHANNELS, _("Audio channels"));
    field(app, grid, 6, SAMPLE_RATE, _("Sample rate (Hz)"));
    field(app, grid, 7, PREVIEW, _("Show preview"));
    g_signal_connect_swapped(app->fields[INPUT], "notify::selected", G_CALLBACK(input_changed), app);

    grid = page(app, "output", _("Output"));
    field(app, grid, 0, FORMAT, _("Format"));
    field(app, grid, 1, VIDEO_BITRATE, _("Video (kbit/s)"));
    field(app, grid, 2, AUDIO_BITRATE, _("Audio (kbit/s)"));
    field(app, grid, 3, ENCODED_FILE, _("Recording"));
    field(app, grid, 4, RAW_FILE, _("Raw video (I420)"));
    field(app, grid, 5, ADD_DATE, _("Add date and time to filenames"));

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
    app->details = gtk_text_view_get_buffer(GTK_TEXT_VIEW(log));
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
