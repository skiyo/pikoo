# Bind the upgrade inputs to the image that was built. No private data here.
file(SHA256 "${APP}" app_sha)
file(SHA256 "${CMAKE_CURRENT_BINARY_DIR}/pikoo-board.json" board_sha)
file(SHA256 "${CMAKE_CURRENT_BINARY_DIR}/pikoo-dependencies.lock" lock_sha)
if(PREVIEW_QVGA)
  set(VIDEO "QVGA")
endif()
file(WRITE "${APP}.identity" "${VIDEO} ${app_sha} ${board_sha} ${lock_sha}\n")
