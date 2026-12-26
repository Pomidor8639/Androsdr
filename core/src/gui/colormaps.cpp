#include <gui/colormaps.h>
#include <filesystem>
#include <utils/flog.h>
#include <fstream>
#include <json.hpp>

using nlohmann::json;

namespace colormaps {
    std::map<std::string, Map> maps;

    void loadMap(std::string path) {
        if (!std::filesystem::is_regular_file(path)) {
            flog::error("Could not load {0}, file doesn't exist", path);
            return;
        }

        json data;
        Map map;
        std::vector<std::string> mapTxt;

        try {
            std::ifstream file(path.c_str());
            file >> data;
            file.close();
            map.name = data["name"];
            map.author = data["author"];
            mapTxt = data["map"].get<std::vector<std::string>>();
        }
        catch (const std::exception&) {
            flog::error("Could not load {0}", path);
            return;
        }

        if (mapTxt.empty()) {
            flog::error("Colormap {0} has no entries", path);
            return;
        }

        map.entryCount = mapTxt.size();
        map.map = new float[mapTxt.size() * 3];
        int i = 0;
        for (auto const& col : mapTxt) {
            if (col.size() < 7) {
                flog::error("Colormap {0} contains invalid color entry '{1}'", path, col);
                delete[] map.map;
                return;
            }
            try {
                map.map[i * 3] = std::stoi(col.substr(1, 2), NULL, 16);
                map.map[(i * 3) + 1] = std::stoi(col.substr(3, 2), NULL, 16);
                map.map[(i * 3) + 2] = std::stoi(col.substr(5, 2), NULL, 16);
            }
            catch (const std::exception&) {
                flog::error("Colormap {0} contains invalid hex color '{1}'", path, col);
                delete[] map.map;
                return;
            }
            i++;
        }

        maps[map.name] = map;
    }
}