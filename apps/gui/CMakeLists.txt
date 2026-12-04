find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Concurrent)
qt_standard_project_setup()

# Arayüz bileşenleri ayrı bir kütüphanede: hem uygulama hem arayüz testleri (tests/test_gui.cpp) kullanır.
qt_add_library(imagelab_gui STATIC
    MainWindow.cpp MainWindow.hpp
    Theme.cpp Theme.hpp
    Widgets.cpp Widgets.hpp
    Delegates.cpp Delegates.hpp
    EmptyState.cpp EmptyState.hpp
    ParamPanel.cpp ParamPanel.hpp
    ImageView.cpp ImageView.hpp
    HistogramView.cpp HistogramView.hpp
    History.cpp History.hpp
    Previewer.cpp Previewer.hpp
    QtBridge.cpp QtBridge.hpp
)
target_include_directories(imagelab_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Qt Concurrent: önizleme arka planda, Qt'nin iş parçacığı havuzunda hesaplanır (Previewer).
target_link_libraries(imagelab_gui PUBLIC imglib Qt6::Widgets PRIVATE Qt6::Concurrent imagelab_warnings)

qt_add_executable(ImageLab WIN32 main.cpp)
target_link_libraries(ImageLab PRIVATE imagelab_gui imagelab_warnings)
