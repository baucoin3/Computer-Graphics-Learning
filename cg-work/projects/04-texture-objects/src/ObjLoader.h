#pragma once
#include <string>
#include <glm/glm.hpp>
#include "Mesh.h"
#include <fstream>
#include <sstream>
#include <vector>   
#include <map>
#include <tuple>
#include <iostream>

// A fully resolved GL vertex: one bundle of attributes = one entry in the
// final vertex buffer. OBJ stores pos/uv/normal in three SEPARATE arrays
// indexed independently per face corner; this struct is what one GL vertex
// looks like once those three pieces have been looked up and combined.
struct ObjVertex {
    glm::vec3 pos = glm::vec3(0.0f);
    glm::vec3 normal = glm::vec3(0.0f);
    glm::vec2 uv = glm::vec2(0.0f);
};

 // Parses one face-vertex token: "12", "12/5", "12//7", or "12/5/7".
// OBJ indices are 1-based; this converts to 0-based so the rest of the
// loader can use them directly as C++ array indices.
// A component missing from the token (no vt, no vn) comes back as -1.


inline void parseFaceVertexToken(const std::string& token, int& vIdx, int& vtIdx, int& vnIdx) {
    vIdx = vtIdx = vnIdx = -1;

    size_t firstSlash = token.find('/');
    if (firstSlash == std::string::npos) {
        // format "v" --position only 
        vIdx = std::stoi(token) -1;
        return;
    }

    vIdx = std::stoi(token.substr(0, firstSlash)) -1;

    size_t secondSlash = token.find('/', firstSlash + 1);
    if (secondSlash == std::string::npos) {
        // format v/vt Position + uv no normal
        vtIdx = std::stoi(token.substr(firstSlash + 1)) -1;
        return;
    }

    // either v//vn or v/vt/vn check by text inbetween third slash
    std::string vtStr = token.substr(firstSlash + 1, secondSlash - firstSlash - 1);
    if (!vtStr.empty()) {
        vtIdx = std::stoi(vtStr) - 1;
    }

    vnIdx = std::stoi(token.substr(secondSlash + 1)) -1;
}

inline Mesh loadObj(const std::string& path) {
    std::ifstream file(path);

    if(!file.is_open()) {
        std::cerr << "Failed to open OBJ file " << path << "\n";
        return Mesh(nullptr, 0, nullptr, 0);;
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;

    std::vector<ObjVertex> outVertices;
    std::vector<unsigned int> outIndicies;

    std::map<std::tuple<int, int, int>, unsigned int> vertexCache;

    bool needsComputedNormals = false;

    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string tag;
        // take next token from line
        iss >> tag;

        if (tag == "v") {
            glm::vec3 p;
            iss >> p.x >> p.y >> p.z;
            positions.push_back(p);
        }
        else if (tag == "vt") {
            glm::vec2 uv;
            iss >>uv.x >> uv.y;
            uvs.push_back(uv);
        }

        else if(tag == "vn") {
            glm::vec3 n;
            iss >> n.x >> n.y >> n.z;
            normals.push_back(n);
        }

        else if (tag == "f") {
            std::string faceTokens[3];
            iss >> faceTokens[0] >> faceTokens[1] >> faceTokens[2];
            unsigned int triangleIndicies[3];

            for (int i =0; i < 3; i++) {
                int vIdx, vtIdx, vnIdx;
                parseFaceVertexToken(faceTokens[i], vIdx, vtIdx, vnIdx);

                auto key = std::make_tuple(vIdx, vtIdx, vnIdx);
                auto it = vertexCache.find(key);

                if (it != vertexCache.end()) {
                    triangleIndicies[i] = it->second;
                } else {
                    ObjVertex vert;
                    vert.pos = positions[vIdx];
                    
                    if (vtIdx >= 0) {
                        vert.uv = uvs[vtIdx];
                    }

                    if (vnIdx >= 0) {
                        vert.normal = normals[vnIdx];
                    } else {
                        needsComputedNormals = true;
                    }
                    unsigned int newIndex = static_cast<unsigned int>(outVertices.size());
                    outVertices.push_back(vert);
                    vertexCache[key] = newIndex;
                    triangleIndicies[i] = newIndex;

                }
            }

            outIndicies.push_back(triangleIndicies[0]);
            outIndicies.push_back(triangleIndicies[1]);
            outIndicies.push_back(triangleIndicies[2]);
        }
    }

    if (needsComputedNormals) {
         for (auto& v: outVertices) {
            v.normal = glm::vec3(0.0f);
         }

         for (size_t i =0; i + 2 < outIndicies.size(); i +=3) {
            unsigned int ia = outIndicies[i];
            unsigned int ib = outIndicies[i + 1];
            unsigned int ic = outIndicies[i + 2];

            glm::vec3 edge1 = outVertices[ib].pos - outVertices[ia].pos;
            glm::vec3 edge2 = outVertices[ic].pos - outVertices[ia].pos;

            glm::vec3 faceNormal = glm::cross(edge1, edge2);

            outVertices[ia].normal += faceNormal;
            outVertices[ib].normal += faceNormal;
            outVertices[ic].normal += faceNormal;
         }

         for(auto& v: outVertices) {
            v.normal = glm::normalize(v.normal);
         }
    }

    // Create mesh from laoded vertices and indecies
    std::vector<float> flatVertices;
    flatVertices.reserve(outVertices.size() * 8);

    for (const auto& v : outVertices) {
        // remember to add the uv
        // add position
         flatVertices.push_back(v.pos.x);
         flatVertices.push_back(v.pos.y);
         flatVertices.push_back(v.pos.z);

        //  add normals
         flatVertices.push_back(v.normal.x);
         flatVertices.push_back(v.normal.y);
         flatVertices.push_back(v.normal.z);

        //  add uv
        flatVertices.push_back(v.uv.x);
        flatVertices.push_back(v.uv.y);
    }

    std::cerr << "loadObj(" << path << "): "
                << positions.size()      << " positions parsed, "
                << outVertices.size()    << " GL vertices after dedup, "
                << (outIndicies.size()/3) << " triangles\n";

    return Mesh(flatVertices.data(), flatVertices.size() * sizeof(float), outIndicies.data(), outIndicies.size());


}