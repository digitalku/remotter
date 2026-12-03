# icons/remmina - The GTK+ Remote Desktop Client
#
# Copyright (C) 2011 Marc-Andre Moreau
# Copyright (C) 2016-2023 Antenore Gatta, Giovanni Panozzo
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street, Fifth Floor,
# Boston, MA  02110-1301, USA.
#
# In addition, as a special exception, the copyright holders give
# permission to link the code of portions of this program with the
# OpenSSL library under certain conditions as described in each
# individual source file, and distribute linked combinations
# including the two.
# You must obey the GNU General Public License in all respects
# for all of the code used other than OpenSSL. If you modify
# file(s) with this exception, you may extend this exception to your
# version of the file(s), but you are not obligated to do so. If you
# do not wish to do so, delete this exception statement from your
# version. If you delete this exception statement from all source
# files in the program, then also delete it here.


set(APPICONSCALE_ACTIONS_DIR "${REMMINA_DATADIR}/icons/hicolor/scalable/actions")
set(APPICONSCALE_EMBLEMS_DIR "${REMMINA_DATADIR}/icons/hicolor/scalable/emblems")

set(APPICONSCALE_ACTIONS_DATA
    scalable/actions/com.digitalku.remotter-camera-photo-symbolic.svg
    scalable/actions/com.digitalku.remotter-connect-symbolic.svg
    scalable/actions/com.digitalku.remotter-disconnect-symbolic.svg
    scalable/actions/com.digitalku.remotter-document-save-symbolic.svg
    scalable/actions/com.digitalku.remotter-document-send-symbolic.svg
    scalable/actions/com.digitalku.remotter-duplicate-symbolic.svg
    scalable/actions/com.digitalku.remotter-dynres-symbolic.svg
    scalable/actions/com.digitalku.remotter-fit-window-symbolic.svg
    scalable/actions/com.digitalku.remotter-fullscreen-symbolic.svg
    scalable/actions/com.digitalku.remotter-multi-monitor-symbolic.svg
    scalable/actions/com.digitalku.remotter-go-bottom-symbolic.svg
    scalable/actions/com.digitalku.remotter-keyboard-symbolic.svg
    scalable/actions/com.digitalku.remotter-pan-down-symbolic.svg
    scalable/actions/com.digitalku.remotter-pan-up-symbolic.svg
    scalable/actions/com.digitalku.remotter-pin-down-symbolic.svg
    scalable/actions/com.digitalku.remotter-pin-up-symbolic.svg
    scalable/actions/com.digitalku.remotter-preferences-system-symbolic.svg
    scalable/actions/com.digitalku.remotter-reconnect-symbolic.svg
    scalable/actions/com.digitalku.remotter-scale-symbolic.svg
    scalable/actions/com.digitalku.remotter-switch-page-symbolic.svg
    scalable/actions/com.digitalku.remotter-system-run-symbolic.svg
    scalable/actions/com.digitalku.remotter-password-reveal-symbolic.svg
    scalable/actions/com.digitalku.remotter-password-conceal-symbolic.svg
    )

set(APPICONSCALE_EMBLEMS_DATA
    scalable/emblems/com.digitalku.remotter-sftp-symbolic.svg
    scalable/emblems/com.digitalku.remotter-ssh-symbolic.svg
    scalable/emblems/com.digitalku.remotter-status-red.svg
    scalable/emblems/com.digitalku.remotter-status-grey.svg
    scalable/emblems/com.digitalku.remotter-status-green.svg
    )

install(FILES ${APPICONSCALE_ACTIONS_DATA} DESTINATION ${APPICONSCALE_ACTIONS_DIR})
install(FILES ${APPICONSCALE_EMBLEMS_DATA} DESTINATION ${APPICONSCALE_EMBLEMS_DIR})

if(WITH_ICON_CACHE)
    gtk_update_icon_cache("${REMMINA_DATADIR}/icons/hicolor")
endif()
