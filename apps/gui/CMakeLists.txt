find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

qt_add_executable(ImageLab WIN32
    main.cpp
)
target_link_libraries(ImageLab PRIVATE imglib Qt6::Widgets imagelab_warnings)
