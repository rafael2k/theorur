/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pipeline.h"
#include <glib/gstdio.h>
#include <string.h>

static void put(GStrv values, Field field, const char *text)
{
    g_free(values[field]);
    values[field] = g_strdup(text);
}

static void profiles(void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *dir = g_dir_make_tmp("theorur-XXXXXX", &error);
    g_assert_no_error(error);
    g_autofree char *path = g_build_filename(dir, "test.cfg", NULL);
    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_assert_true(g_file_set_contents(path, "pass=a=b \r\npublic=sim\r\nserver=\r\n", -1, &error));
    g_auto(GStrv) config = config_load(file, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(config[PUBLIC], ==, "yes");
    g_assert_cmpstr(config[PASSWORD], ==, "a=b ");
    g_assert_cmpstr(config[SERVER], ==, "");
    g_free(config[DESCRIPTION]);
    config[DESCRIPTION] = g_strnfill(10000, 'a');
    g_assert_true(config_save(config, file, &error));
    GStatBuf info;
    g_assert_cmpint(g_stat(path, &info), ==, 0);
    g_assert_cmpint(info.st_mode & 0777, ==, 0600);
    g_auto(GStrv) result = config_load(file, &error);
    g_assert_no_error(error);
    g_assert_true(g_strv_equal((const char *const *)config, (const char *const *)result));
    g_assert_true(g_file_set_contents(path, "broken", -1, &error));
    g_assert_null(config_load(file, &error));
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
    g_remove(path);
    g_rmdir(dir);
}

static void trial(void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *path = g_test_build_filename(G_TEST_DIST, "trial-config.cfg", NULL);
    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_auto(GStrv) config = config_load(file, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(config[INPUT], ==, "Test");
    put(config, PREVIEW, "0");
    put(config, MOUNTPOINT, " //demo.ogv");
    put(config, PASSWORD, "abc \" ! fakesink $%&");
    g_autoptr(GstElement) pipeline = pipeline_new(config, &error);
    g_assert_no_error(error);
    g_autoptr(GstElement) sink = gst_bin_get_by_name(GST_BIN(pipeline), "icecast");
    g_autofree char *mount = NULL, *password = NULL;
    g_object_get(sink, "mount", &mount, "password", &password, NULL);
    g_assert_cmpstr(mount, ==, "/demo.ogv");
    g_assert_cmpstr(password, ==, config[PASSWORD]);
}

static void invalid(void)
{
    g_auto(GStrv) config = config_new();
    put(config, SERVER, "localhost");
    const Field fields[] = { PORT, SIZE, FPS, FPS, INPUT, VIDEO_BITRATE };
    const char *bad[] = { "65536", "", "2/0", "30 ! fakesink", "Bogus", "9999999999999" };
    for (guint i = 0; i < G_N_ELEMENTS(fields); i++) {
        g_autoptr(GError) error = NULL;
        char *original = config[fields[i]];
        config[fields[i]] = (char *)bad[i];
        g_assert_null(pipeline_new(config, &error));
        g_assert_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
        config[fields[i]] = original;
    }
}

/* Build optional capture paths without opening any hardware. */
static void capture(gconstpointer input)
{
    g_auto(GStrv) v = config_new();
    put(v, INPUT, input);
    put(v, SERVER, "localhost");
    put(v, PREVIEW, "0");
    g_autoptr(GError) error = NULL;
    g_autoptr(GstElement) pipeline = pipeline_new(v, &error);
    if (g_error_matches(error, GST_PARSE_ERROR, GST_PARSE_ERROR_NO_SUCH_ELEMENT)) {
        g_test_skip(error->message);
        return;
    }
    g_assert_no_error(error);
    g_assert_nonnull(pipeline);
}

static void record(gconstpointer format)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *dir = g_dir_make_tmp("theorur-XXXXXX", &error);
    g_assert_no_error(error);
    g_auto(GStrv) v = config_new();
    put(v, FORMAT, format);
    put(v, PREVIEW, "0");
    put(v, SIZE, "320x240");
    put(v, FPS, "30000/1001");
    g_free(v[ENCODED_FILE]);
    v[ENCODED_FILE] = g_build_filename(dir, "out ! video", NULL);
    g_free(v[RAW_FILE]);
    v[RAW_FILE] = g_build_filename(dir, "raw", NULL);
    g_autoptr(GstElement) pipeline = pipeline_new(v, &error);
    g_assert_no_error(error);
    g_autoptr(GstElement) picture = gst_bin_get_by_name(GST_BIN(pipeline), "testvideo");
    g_autoptr(GstElement) sound = gst_bin_get_by_name(GST_BIN(pipeline), "testaudio");
    g_object_set(picture, "num-buffers", 24, NULL);
    g_object_set(sound, "num-buffers", 38, NULL);
    g_autoptr(GstBus) bus = gst_element_get_bus(pipeline);
    g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PLAYING), !=, GST_STATE_CHANGE_FAILURE);
    g_autoptr(GstMessage) msg = gst_bus_timed_pop_filtered(
        bus, GST_SECOND * 5, GST_MESSAGE_ERROR | GST_MESSAGE_EOS);
    g_assert_nonnull(msg);
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR)
        gst_message_parse_error(msg, &error, NULL);
    g_assert_no_error(error);
    gst_element_set_state(pipeline, GST_STATE_NULL);
    g_autofree char *data = NULL;
    gsize length;
    g_assert_true(g_file_get_contents(v[ENCODED_FILE], &data, &length, &error));
    g_assert_cmpuint(length, >, 1000);
    const char *magic = g_str_has_prefix(format, "Ogg") ? "OggS" : "\x1a\x45\xdf\xa3";
    g_assert_cmpmem(data, 4, magic, 4);
    GStatBuf info;
    g_assert_cmpint(g_stat(v[RAW_FILE], &info), ==, 0);
    g_assert_cmpint(info.st_size, >=, 320 * 240 * 3 / 2);
    g_assert_null(pipeline_new(v, &error));
    g_assert_error(error, G_FILE_ERROR, G_FILE_ERROR_EXIST);
    g_remove(v[ENCODED_FILE]);
    g_remove(v[RAW_FILE]);
    g_rmdir(dir);
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/config/profiles", profiles);
    g_test_add_func("/config/trial", trial);
    g_test_add_func("/pipeline/invalid", invalid);
    g_test_add_data_func("/pipeline/ogg", formats[0], record);
    g_test_add_data_func("/pipeline/webm", formats[1], record);
    for (int i = 1; inputs[i]; i++) {
        g_autofree char *path = g_strconcat("/capture/", inputs[i], NULL);
        g_test_add_data_func(path, inputs[i], capture);
    }
    return g_test_run();
}
