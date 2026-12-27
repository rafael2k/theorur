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

#ifndef __CONFIG_FILES_H__
#define __CONFIG_FILES_H__

/* writes theorur config file to disk. if opt != 0, save in path, else, save in theorur config directory */
gboolean theorur_config_store( char opt, char *save_path);

gboolean theorur2theoracmd_cfg();

#endif
