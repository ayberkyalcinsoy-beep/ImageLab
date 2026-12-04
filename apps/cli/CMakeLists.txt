add_executable(imglib-cli main.cpp)
target_link_libraries(imglib-cli PRIVATE imglib imagelab_warnings)
if(WIN32)
    # CommandLineToArgvW: Türkçe karakterli dosya adlarını komut satırından doğru almak için
    target_link_libraries(imglib-cli PRIVATE shell32)
endif()
