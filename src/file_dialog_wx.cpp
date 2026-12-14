#include "file_dialog.hpp"
#include <wx/filedlg.h>
#include <wx/weakref.h>
void chooseFile(wxWindow* parent,FilePurpose purpose,FileCallback done,
    const std::filesystem::path& directory,const std::string& filename) {
    bool saving=purpose==FilePurpose::SaveEsx || purpose==FilePurpose::SaveWav;
    bool esx=purpose==FilePurpose::OpenEsx || purpose==FilePurpose::SaveEsx;
    wxString message=purpose==FilePurpose::OpenEsx?"Open ESX-1 Library":purpose==FilePurpose::OpenWav?"Import a 16-bit PCM WAV":purpose==FilePurpose::ReplaceWav?"Replace the sample with a 16-bit PCM WAV":purpose==FilePurpose::SaveEsx?"Save an ESX Copy":"Export the Full Sample as WAV";
    wxFileDialog dialog(parent,message,wxString::FromUTF8(directory.u8string()),wxString::FromUTF8(filename),
        esx?"ESX libraries (*.esx)|*.esx|All files|*":"WAV audio (*.wav)|*.wav|All files|*",
        saving?wxFD_SAVE|wxFD_OVERWRITE_PROMPT:wxFD_OPEN|wxFD_FILE_MUST_EXIST);
    wxWeakRef<wxWindow> owner(parent);
    FileSelection selected;
    if(dialog.ShowModal()==wxID_OK) selected=std::filesystem::u8path(dialog.GetPath().utf8_string());
    if(owner) owner->CallAfter([done,selected]{done(selected);});
}
