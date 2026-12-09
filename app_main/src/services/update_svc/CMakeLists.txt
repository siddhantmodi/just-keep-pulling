# SPDX-License-Identifier: Apache-2.0

target_sources(app PRIVATE src/update_svc.cpp)

# img_mgmt.h includes MCUboot's headers.
target_link_libraries(app PRIVATE MCUBOOT_BOOTUTIL)
