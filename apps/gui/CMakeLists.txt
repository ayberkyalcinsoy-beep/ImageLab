find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

# Arayüz bileşenleri ayrı bir kütüphanede: hem uygulama hem arayüz testleri (tests/test_gui.cpp) kullanır.
qt_add_library(imagelab_gui STATIC
    MainWindow.cpp MainWindow.hpp
    ParamPanel.cpp ParamPanel.hpp
    ImageView.cpp ImageView.hpp
    QtBridge.cpp QtBridge.hpp
)
target_include_directories(imagelab_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(imagelab_gui PUBLIC imglib Qt6::Widgets PRIVATE imagelab_warnings)

qt_add_executable(ImageLab WIN32 main.cpp)
target_link_libraries(ImageLab PRIVATE imagelab_gui imagelab_warnings)
