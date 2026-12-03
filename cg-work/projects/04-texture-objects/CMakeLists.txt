add_gl_project(texture-objects src/main.cpp src/stb_image_impl.cpp)

target_compile_definitions(texture-objects PRIVATE
    SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders/"
    MODEL_DIR="${CMAKE_CURRENT_SOURCE_DIR}/models/"
    TEXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/textures/")
