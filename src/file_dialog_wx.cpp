#include "file_dialog.hpp"
#include <wx/filedlg.h>
std::optional<std::filesystem::path> chooseFile(wxWindow* parent,FilePurpose purpose,
    const std::filesystem::path& directory,const std::string& filename) {
    bool saving=purpose==FilePurpose::SaveEsx || purpose==FilePurpose::SaveWav;
    bool esx=purpose==FilePurpose::OpenEsx || purpose==FilePurpose::SaveEsx;
    wxString message=purpose==FilePurpose::OpenEsx?"Apri libreria ESX-1":purpose==FilePurpose::OpenWav?"Importa un WAV PCM a 16 bit":purpose==FilePurpose::SaveEsx?"Salva una copia ESX":"Esporta il campione completo in WAV";
    wxFileDialog dialog(parent,message,wxString::FromUTF8(directory.u8string()),wxString::FromUTF8(filename),
        esx?"Librerie ESX (*.esx)|*.esx|Tutti i file|*":"Audio WAV (*.wav)|*.wav|Tutti i file|*",
        saving?wxFD_SAVE|wxFD_OVERWRITE_PROMPT:wxFD_OPEN|wxFD_FILE_MUST_EXIST);
    if(dialog.ShowModal()!=wxID_OK)return std::nullopt;
    return std::filesystem::u8path(dialog.GetPath().utf8_string());
}
