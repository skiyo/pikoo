if(NOT PIKOO_WAKE AND NOT PIKOO_WAKE_BENCHMARK)
  idf_component_register()
  return()
endif()
# kiss_fft_int16.cc includes both FFT implementations in its own namespace.
# Keep the upstream host tests and desktop tools out of the component.
set(FEATURES
    fft.cc fft_util.cc filterbank.cc filterbank_util.cc frontend.cc frontend_util.cc
    kiss_fft_int16.cc log_lut.cc log_scale.cc log_scale_util.cc
    noise_reduction.cc noise_reduction_util.cc pcan_gain_control.cc
    pcan_gain_control_util.cc window.cc window_util.cc)
list(TRANSFORM FEATURES PREPEND "tensorflow/lite/experimental/microfrontend/lib/")
idf_component_register(SRCS ${FEATURES} INCLUDE_DIRS "." "kissfft")
target_compile_definitions(${COMPONENT_LIB} PRIVATE FIXED_POINT=16)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error)
