/*  Copyright (C) 2006-2014 Rafael Diniz <rafael@riseup.net> 

    This file is part of Theorur.
    Theorur is GUI for video streaming.

    Theorur is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    Theorur is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Theorur.  If not, see <http://www.gnu.org/licenses/>.

*/

#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <libintl.h>

#include <gtk/gtk.h>

#include "global.h"
#include "constants.h"
#include "config_files.h"

/* function inspired from darkice */
char *file_add_date(char *filename) {
    unsigned int size;
    char *s;
    char *strdate;
    char *last;
    char *slash;
    time_t now;


    strdate = (char *) calloc(128, sizeof(char));
    now     = time(NULL);
    strftime(strdate, 128, "-%Y.%m.%d-%H:%M.%S", localtime (&now));

    /* search for a "/" as we don't want to append the date to the directory part of the path  */
    slash = strrchr( filename, '/');

    /* search for the part before the extension of the file name */
    if ( !(last = strrchr( filename, '.')) ) {
	last = (char *) filename + strlen(filename);
    }

    if (slash > last)
      last = (char *) filename + strlen(filename);
  
    size = strlen(filename) + strlen(strdate) + 1;
    s = (char *) calloc(size, sizeof(char));
  
    memcpy(s, filename, strlen(filename) - strlen(last));
    memcpy(s + strlen(filename) -  strlen(last), strdate, strlen(strdate));
    memcpy(s + strlen(filename) -  strlen(last) + strlen(strdate),
	   last,
	   strlen(last));
    s[size-1] = '\0';
  
    free(strdate);

    return s;
  
}

gboolean theorur_config_store(char opt, char *save_path) {
    int i;
    char mp[512];
    char *server;
    char *port;
    char *mountpoint;
    char *pass;
    char *localdump_enc;
    char *localdump_raw;
    char *streamname;
    char *description;
    char *url;
    char *genre;
    char *aquality;
    char *vquality;
    char *input;
    char *streamingtype;
    char *achannel;
    char *asamplerate;
    char *vfps;
    char *vsize;
    char *v4ldevice;
    char *adevice;
    char *public;
    char adddate;
    char reconnect;
    char showpreview;
    char textoverlay[MAX_TEXT_OVERLAY_SIZE];


    FILE *f_theorur_cfg;
  
    /* Entry inputs */
    server = (char *) gtk_entry_get_text ( (GtkEntry *) entry_server);
    port = (char *) gtk_entry_get_text (( GtkEntry *) entry_port);
    mountpoint = (char *) gtk_entry_get_text ( (GtkEntry *) entry_mountpoint);
    pass = (char *) gtk_entry_get_text ( (GtkEntry *) entry_pass);
    localdump_enc = (char *) gtk_entry_get_text ( (GtkEntry *) entry_localdump_enc);
    localdump_raw = (char *) gtk_entry_get_text ( (GtkEntry *) entry_localdump_raw);
    streamname = (char *) gtk_entry_get_text ( (GtkEntry *) entry_streamname);
    description = (char *) gtk_entry_get_text ( (GtkEntry *) entry_description);
    url = (char *) gtk_entry_get_text ( (GtkEntry *) entry_url);
    genre = (char *) gtk_entry_get_text ( (GtkEntry *) entry_genre);

    adddate = (char) (gtk_toggle_button_get_active ( GTK_TOGGLE_BUTTON (checkbutton_adddate) ))? '1': '0';
    reconnect = (char) (gtk_toggle_button_get_active ( GTK_TOGGLE_BUTTON (checkbutton_reconnect) ))? '1': '0';

    showpreview = (char) (gtk_toggle_button_get_active ( GTK_TOGGLE_BUTTON (checkbutton_showpreview) ))? '1': '0';

    
    /* Combo box inputs */
    input = (char *) gtk_entry_get_text ( GTK_ENTRY( GTK_COMBO(combo_input)->entry));
    streamingtype = (char *) gtk_entry_get_text ( GTK_ENTRY( GTK_COMBO(combo_streamingtype)->entry));
    achannel = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO (combo_achannel)->entry ));
    asamplerate = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_asamplerate)->entry));
    vfps = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_vfps)->entry));
    vsize = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_vsize)->entry));
    v4ldevice = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_v4ldevice)->entry));
    adevice = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_adevice)->entry));
    public = (char *) gtk_entry_get_text  ( GTK_ENTRY(GTK_COMBO(combo_public)->entry));
    aquality = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_aquality)->entry) );
    vquality = (char *) gtk_entry_get_text ( GTK_ENTRY(GTK_COMBO(combo_vquality)->entry) );

  

    if (!( f_theorur_cfg = (opt != 0)? fopen(theorur_cfg, "w") : fopen(save_path, "w"))) {
	printf("Error: Cannot open %s\n", (opt != 0)? theorur_cfg: save_path);
	return FALSE;
    }

    /* If the mountpoint start with a slash, remove it. The slash will be put back for gstreamer */
    i = 0;
    while( mountpoint[i] == ' ' || mountpoint[i] == '/' ) i++;
    strcpy (mp, mountpoint+i);
  

    /* Entry writes */
    fprintf (f_theorur_cfg, "server=%s\n", server);
    fprintf (f_theorur_cfg, "port=%s\n", port);
    fprintf (f_theorur_cfg, "mountpoint=%s\n", mp);
    fprintf (f_theorur_cfg, "pass=%s\n", pass);
    fprintf (f_theorur_cfg, "localdump_enc=%s\n", localdump_enc);
    fprintf (f_theorur_cfg, "localdump_raw=%s\n", localdump_raw);
    fprintf (f_theorur_cfg, "streamname=%s\n", streamname);
    fprintf (f_theorur_cfg, "description=%s\n", description);
    fprintf (f_theorur_cfg, "url=%s\n", url);
    fprintf (f_theorur_cfg, "genre=%s\n", genre);
    fprintf (f_theorur_cfg, "aquality=%s\n", aquality);
    fprintf (f_theorur_cfg, "vquality=%s\n", vquality);
    fprintf (f_theorur_cfg, "input=%s\n", input);
    fprintf (f_theorur_cfg, "streamingtype=%s\n", streamingtype);
    fprintf (f_theorur_cfg, "achannel=%s\n", achannel);
    fprintf (f_theorur_cfg, "asamplerate=%s\n", asamplerate);
    fprintf (f_theorur_cfg, "vfps=%s\n", vfps);
    fprintf (f_theorur_cfg, "vsize=%s\n", vsize);
    fprintf (f_theorur_cfg, "v4ldevice=%s\n", v4ldevice);
    fprintf (f_theorur_cfg, "adevice=%s\n", adevice);
    fprintf (f_theorur_cfg, "public=%s\n", public);
    fprintf (f_theorur_cfg, "adddate=%c\n", adddate);
    fprintf (f_theorur_cfg, "reconnect=%c\n", reconnect);
    fprintf (f_theorur_cfg, "showpreview=%c\n", showpreview);

  
    fclose (f_theorur_cfg);
  
    return TRUE;
}

gboolean theorur2theoracmd_cfg() {
    FILE *f_theorur_cfg;
    int x, y;
    int adddate_flag = 0;
    int showpreview_flag = 0;

    /* strings section */
    char foo[256] = {0};
    char server[256] = {0};
    char port[128] = {0};
    char mountpoint[128] = {0};
    char pass[128] = {0};
    char localdump_enc[512] = {0};
    char localdump_raw[512] = {0};
    char streamname[128] = {0};
    char description[256] = {0};
    char url[256] = {0};
    char genre[128] = {0};
    char aquality[128] = {0};
    char vquality[128] = {0};
    char input[128] = {0};
    char streamingtype[128] = {0};
    char achannel[128] = {0};
    char asamplerate[128] = {0};
    char vfps[128] = {0};
    char vsize[128] = {0};
    char v4ldevice[128] = {0};
    char adevice[128] = {0};
    char public[128] = {0};
    char adddate;
    char reconnect;
    char showpreview;

    if (!(f_theorur_cfg = fopen(theorur_cfg, "r"))) {
	printf("Error: Cannot open %s\n", theorur_cfg);
	exit (-1);
    }
  
    /* read de configuration from theorur config file */
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, server);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, port);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, mountpoint);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, pass);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, localdump_enc);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, localdump_raw);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, streamname);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, description);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, url);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, genre);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, aquality);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, vquality);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, input);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, streamingtype);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, achannel);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, asamplerate);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, vfps);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, vsize);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, v4ldevice);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, adevice);
    fscanf(f_theorur_cfg, "%[^=]=%[^\n]\n", foo, public);
    fscanf(f_theorur_cfg, "%[^=]=%c\n", foo, &adddate);
    fscanf(f_theorur_cfg, "%[^=]=%c\n", foo, &reconnect);  
    fscanf(f_theorur_cfg, "%[^=]=%c\n", foo, &showpreview);  

    if (reconnect == '1') 
	reconnect_flag = 1;

    if (adddate == '1') 
	adddate_flag = 1;

    if (showpreview == '1') 
	showpreview_flag = 1;

    sscanf(vsize,"%dx%d", &x, &y);

    if (!strcmp(public, "yes"))
	strcpy(public, "true");
    else
	strcpy(public, "false");

    char gst_showpreview[128];
    gst_showpreview[0] = 0;
    if (showpreview_flag)
    {
	strcpy(gst_showpreview, " tee name=xx ! queue ! autovideosink xx. ! queue ! ");
    }

// gst-launch-1.0 v4l2src ! queue ! video/x-raw,width=320,height=240 ! tee name=tscreen ! queue ! autovideosink tscreen. ! queue ! videorate ! video/x-raw,framerate=30/1 ! queue ! vp8enc ! queue ! webmmux name=mux alsasrc ! queue ! audioconvert ! vorbisenc ! queue ! queue ! mux. mux. ! queue ! shout2send ip="localhost" port="8000" password="" mount="/teste.ogv" public="true" streamname=" " description=" " genre=" " url=" " 

    char gst_videoprop[512];
    char gst_audioprop[512];
    switch (gst_launch_ver) 
    {
    case GST_LAUNCH_1_0:
      sprintf(gst_videoprop, "video/x-raw,width=%d,height=%d ! queue ! videorate ! video/x-raw,framerate=%s ", x, y, vfps);
      sprintf(gst_audioprop, "audio/x-raw,channels=%d,rate=%d,depth=16 ! audioconvert ",atoi(achannel), atoi(asamplerate));
      break;
    case GST_LAUNCH_0_1:
    default:
        sprintf(gst_videoprop, "videorate force-fps=%s ! videoscale ! video/x-raw-yuv, width=%d, height=%d", vfps, x, y);
	sprintf(gst_audioprop, "audio/x-raw-int,channels=%d,rate=%d,depth=16 ! audioconvert",atoi(achannel), atoi(asamplerate));
	break;
    }

    /* Lets define our audio source gst bin */
    char gst_audio_source[512];
    char gst_video_source[512];

    /* Card input and card video standard is lacking */
    if (!strcmp(input, gettext("V4L2 + Alsa"))){
      //	sprintf(gst_audio_source, "alsasrc device=%s ! audioconvert ! audio/x-raw-int, rate=%d, channels=%d", adevice, atoi(asamplerate), atoi(achannel));
        sprintf(gst_audio_source, "alsasrc  device=%s", adevice);
	sprintf(gst_video_source, "v4l2src norm=\"NTSC\" device=%s force-aspect-ratio=false ", v4ldevice);
    }

    /* Card input and card video standard is lacking, also pulse device name lacking */
    if (!strcmp(input, gettext("V4L2 + Pulse"))){
      //        sprintf(gst_audio_source, "pulsesrc ! audioconvert ! audio/x-raw-int, rate=%d, channels=%d", atoi(asamplerate), atoi(achannel));
        sprintf(gst_audio_source, "pulsesrc");
	sprintf(gst_video_source, "v4l2src norm=\"NTSC\" device=%s", v4ldevice);
    }

    /* Totally untested! - gstreamer not working for isdb-t... */
    if (!strcmp(input, gettext("DVB"))){
	sprintf(gst_audio_source, "ts. ! queue ! avdec_aac_latm");
	// sprintf(gst_video_source, "dvbsrc ! queue ! tsdemux name=ts ! queue ! ffdec_h264");
	sprintf(gst_video_source, "filesrc location=/tmp/fifo.ts ! queue ! tsdemux name=ts ! queue ! h264parse ! avdec_h264");
    }

    /* Totally untested! */
    if (!strcmp(input, gettext("Firewire"))){
	sprintf(gst_audio_source, "dv.");
	sprintf(gst_video_source, "dv1394src ! queue ! dvdemux name=dv ! queue ! ffdec_dvvideo");
    }

    /* Totally missing */
    if (!strcmp(input, gettext("Blackmagic"))){
	sprintf(gst_audio_source, "dk.");
	sprintf(gst_video_source, "decklinksrc name=dk");
    }

    if (!strcmp(input, gettext("Test"))){
        sprintf(gst_audio_source, "audiotestsrc wave=ticks");
	sprintf(gst_video_source, "videotestsrc is-live=true typefind=true pattern=18 ! textoverlay auto-resize=true font-desc=\"Sans 24\" text=\"Theorur live streamer rocks!\"");
    }

    char gst_vcodec[512];
    char gst_acodec[512];
    char gst_mux[512];
  
    if (!strcmp(streamingtype, gettext("WebM/VP8/Vorbis"))){
	switch (gst_launch_ver) 
	{
	case GST_LAUNCH_1_0:
	    sprintf(gst_vcodec, "vp8enc end-usage=1 target-bitrate=%d cpu-used=2", atoi(vquality)*1000);
	    break;
	case GST_LAUNCH_0_1:
	default:
	    sprintf(gst_vcodec, "vp8enc mode=1 bitrate=%d speed=2", atoi(vquality)*1000);
	    break;
	}
	sprintf(gst_mux, "webmmux streamable=true");
    }

    if (!strcmp(streamingtype, gettext("Ogg/Theora/Vorbis"))){
	sprintf(gst_vcodec, "theoraenc bitrate=%d speed-level=1", atoi(vquality));
	sprintf(gst_mux, "oggmux");  
    }
  
    /* TODO: set the samplerate and number of channels */
    sprintf(gst_acodec, "vorbisenc bitrate=%d", atoi(aquality)*1000);
	
    char gst_shout[512];
    sprintf(gst_shout, "shout2send ip=\"%s\" port=\"%s\" password=\"%s\" mount=\"/%s\" public=\"%s\" streamname=\"%s\" description=\"%s\" genre=\"%s\" url=\"%s\"", server, port, pass, mountpoint, public, *streamname?streamname:" ", *description?description:" ", *genre?genre:" ", *url?url:" ");

    
    char gst_localdump_enc[512] = {0};
    if (strcmp(localdump_enc, ""))
    {
	if (adddate_flag == 1)
	{
	    char *new_name = file_add_date(localdump_enc);
	    sprintf(gst_localdump_enc, "tee name=le ! filesink location=%s le. ! queue !", new_name);
	    free(new_name);
	}
	else
	{
	    sprintf(gst_localdump_enc, "tee name=le ! filesink location=%s le. ! queue !", localdump_enc);
	}
    }

    /* Not yet implemented! */
    char gst_localdump_raw[512] = {0};
    if (strcmp(localdump_raw, ""))
    {
	if (adddate_flag == 1)
	{
	    char *new_name = file_add_date(localdump_raw);
	    sprintf(gst_localdump_raw, "tee name=lr lr.! filesink location=%s lr. ! queue !", new_name);
	    free(new_name);
	}
	else
	{
	    sprintf(gst_localdump_raw, "tee name=lr lr.! filesink location=%s lr. ! queue !", localdump_raw);
	}
    }

    // workaround for raw local dump, which does not work with V4L2 + Alsa yet...
    if (!strcmp(input, gettext("V4L2 + Alsa")) || !strcmp(input, gettext("V4L2 + Pulse")))
    {
        gst_localdump_raw[0] = 0;
    }

    /* command line assembly... */
    sprintf(theorur_cmd, "%s -v -e %s ! queue ! %s %s ! queue ! %s %s ! queue ! %s name=mux  %s ! queue ! %s ! queue ! %s ! mux. mux. ! queue ! %s %s > %s 2>&1", gst_launch_cmd, gst_video_source, gst_localdump_raw, gst_videoprop, gst_showpreview, gst_vcodec, gst_mux, gst_audio_source, gst_audioprop, gst_acodec, gst_localdump_enc, gst_shout, theorur_temp);
 
  
    fclose(f_theorur_cfg);


    return TRUE;
}
