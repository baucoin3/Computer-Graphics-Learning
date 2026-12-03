#pragma once
#include <glad/glad.h>
#include <string>
#include <iostream>
#include "stb_image.h"

class Texture {
    public:
        GLuint id = 0;

        explicit Texture(const std::string& path){
            stbi_set_flip_vertically_on_load(true); //flip the texture for open gl standard it expects 0,0 to be bottom left

            int width, height, channels;

            unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 0);
            if(!data) {
                std::cerr << "Failed to load texture: " << path << "\n";
                return;
            }

            GLenum format = (channels == 4) ? GL_RGBA : channels == 3 ? GL_RGB : GL_RED;

            glGenTextures(1, &id);

            glBindTexture(GL_TEXTURE_2D, id);
            glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);

            glGenerateMipmap(GL_TEXTURE_2D);

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

            stbi_image_free(data);
            glBindTexture(GL_TEXTURE_2D, 0);
        }

        ~Texture() { if (id) glDeleteTextures(1, &id); }
        Texture(const Texture&) = delete;
        Texture& operator=(const Texture&) = delete;

        void bind(GLuint unit = 0) const {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, id);
        }
};