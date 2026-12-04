# Örnek görüntü üreticisi: samples/ klasöründeki demo görüntülerini koddan çizer.
#   cmake --build build/release --target imagelab_samples
#   build/release/tools/imagelab_samples samples
add_executable(imagelab_samples gen_samples.cpp)
target_link_libraries(imagelab_samples PRIVATE imglib imagelab_warnings)
