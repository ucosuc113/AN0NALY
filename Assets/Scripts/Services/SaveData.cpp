#include "SaveData.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Text.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace strace;

namespace anomaly {

std::wstring SaveData::Folder() {
#ifdef _WIN32
    wchar_t* appData = nullptr;
    size_t len = 0;
    if (_wdupenv_s(&appData, &len, L"APPDATA") != 0 || !appData) return L"";
    std::wstring folder = std::wstring(appData) + L"\\STRACE\\AN0NALY";
    std::free(appData);
    return folder;
#else
    static bool warned = false;
    if (!warned) {
        warned = true;
        Log::Warn(L"[save] esta plataforma todavia no tiene carpeta de datos: no se guardan finales ni ajustes");
    }
    return L"";
#endif
}

bool SaveData::Read(const std::string& name, std::string& out) {
    const std::wstring folder = Folder();
    if (folder.empty()) return false;
    std::ifstream in(std::filesystem::path(folder) / Utf8ToWide(name), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool SaveData::Write(const std::string& name, const std::string& text) {
    const std::wstring folder = Folder();
    if (folder.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    // Primero a un temporal y despues se renombra: un corte de luz a mitad de
    // escritura no puede dejar el archivo de finales a medias, que al leerse
    // borraria todos los que el jugador ya habia visto.
    const std::filesystem::path final = std::filesystem::path(folder) / Utf8ToWide(name);
    const std::filesystem::path tmp = final.wstring() + L".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            Log::Warn(L"[save] no se pudo escribir " + tmp.wstring());
            return false;
        }
        out << text;
    }
    std::filesystem::rename(tmp, final, ec);
    if (ec) {
        Log::Warn(L"[save] no se pudo reemplazar " + final.wstring());
        return false;
    }
    return true;
}

} // namespace anomaly
