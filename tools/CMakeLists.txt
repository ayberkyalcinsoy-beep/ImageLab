# Örnek görüntü üreticisi: samples/ klasöründeki demo görüntülerini koddan çizer.
#   cmake --build build/release --target imagelab_samples
#   build/release/tools/imagelab_samples samples
add_executable(imagelab_samples gen_samples.cpp)
target_link_libraries(imagelab_samples PRIVATE imglib imagelab_warnings)

# Uygulama simgesi üreticisi: logoyu (theme::logo) apps/gui/resources/ImageLab.ico dosyasına yazar.
# Logo değişince bir kez çalıştırılır:
#   build/release/tools/imagelab_icon apps/gui/resources/ImageLab.ico
if(IMAGELAB_BUILD_GUI)
    add_executable(imagelab_icon make_icon.cpp)
    target_link_libraries(imagelab_icon PRIVATE imagelab_gui imagelab_warnings)
endif()
