#include "esx.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

static int hardwareSlot(const std::string& value) {
    bool stereo=value.size()==4 && value.back()=='S';
    auto digits=stereo?value.substr(0,3):value;
    if(digits.size()!=3 || digits.find_first_not_of("0123456789")!=std::string::npos)
        throw std::runtime_error("Slot non valido: usa 000-255 oppure 000S-127S.");
    auto n=std::stoi(digits);
    if(n>(stereo?127:255)) throw std::runtime_error("Slot fuori dal banco mono o stereo.");
    return n+(stereo?256:0);
}
static int inspectMain(int argc, char** argv) {
    try {
        if (argc<2) { std::cerr << "Usage: esx-inspect file.esx [--wav SLOT output.wav | --save-copy output.esx | --rename SLOT NAME output.esx | --import input.wav SLOT NAME output.esx | --replace input.wav SLOT output.esx | --delete-preview SLOT[,SLOT...] | --delete SLOT[,SLOT...] output.esx [--allow-assigned] | --copy-preview SOURCE DEST | --move-preview SOURCE DEST | --copy SOURCE DEST output.esx [--allow-assigned-target] | --move SOURCE DEST output.esx [--allow-assigned-target]]\n"; return 2; }
        auto path=std::filesystem::u8path(argv[1]);
        auto doc=esx::Document::load(path);
        std::size_t mono=0,stereo=0;
        for (const auto& s:doc.samples()) (s.channels==1 ? mono : stereo)++;
        std::cout << "bytes=" << doc.originalBytes().size() << " mono=" << mono << " stereo=" << stereo
                  << " audio_bytes=" << doc.audioBytes() << " pattern_slots=" << doc.patterns().size()
                  << " song_slots=" << doc.songs().size() << '\n';
        for (const auto& w:doc.warnings()) std::cerr << "warning: " << w << '\n';
        if(argc>=3) {
            std::string action=argv[2];
            bool previewOnly=action=="--copy-preview" || action=="--move-preview";
            bool transfer=action=="--copy" || action=="--move";
            if(previewOnly || transfer) {
                if((previewOnly && argc!=5) || (transfer && argc!=6 && !(argc==7 && std::string(argv[6])=="--allow-assigned-target")))
                    throw std::runtime_error("Usa --copy/--move ORIGINE DESTINAZIONE copia.esx [--allow-assigned-target], oppure --copy-preview/--move-preview ORIGINE DESTINAZIONE.");
                auto source=hardwareSlot(argv[3]),destination=hardwareSlot(argv[4]);
                bool move=action=="--move" || action=="--move-preview";
                auto p=doc.previewTransfer(source,destination,move);
                std::cout << "transfer=" << (move?"move":"copy") << " source=" << argv[3] << " destination=" << argv[4]
                          << " audio_before=" << p.audioBytesBefore << " audio_after=" << p.audioBytesAfter
                          << " source_patterns=" << p.sourcePatterns.size() << " destination_patterns=" << p.destinationPatterns.size()
                          << " assignments_to_update=" << p.assignmentsToUpdate << '\n';
                if(transfer) {
                    doc.transferSample(source,destination,move,argc==7);
                    doc.saveCopy(std::filesystem::u8path(argv[5]));
                    std::cout << "transferred=1\n";
                }
                return 0;
            }
        }
        if((argc==4 && std::string(argv[2])=="--delete-preview") ||
           ((argc==5 || (argc==6 && std::string(argv[5])=="--allow-assigned")) && std::string(argv[2])=="--delete")) {
            std::string input=argv[3],slot;
            if(input.empty() || input.back()==',') throw std::runtime_error("Indica uno o più slot separati da virgole.");
            std::vector<int> numbers;
            std::istringstream slots(input);
            while(std::getline(slots,slot,',')) {
                auto found=std::find_if(doc.samples().begin(),doc.samples().end(),[&](const auto& s){return s.slot()==slot;});
                if(found==doc.samples().end()) throw std::runtime_error("Slot campione non trovato: "+slot);
                numbers.push_back(found->number);
            }
            auto preview=doc.previewDeletion(numbers);
            std::cout << "delete_count=" << preview.numbers.size() << " freed_audio_bytes=" << preview.audioBytes
                      << " freed_storage_bytes=" << preview.storageBytes << " affected_patterns=" << preview.patterns.size() << '\n';
            for(int p:preview.patterns) std::cout << "affected_pattern=" << doc.patterns()[p].slot() << '\n';
            if(std::string(argv[2])=="--delete") {
                doc.deleteSamples(numbers,argc==6);
                doc.saveCopy(std::filesystem::u8path(argv[4]));
                std::cout << "deleted=" << preview.numbers.size() << '\n';
            }
            return 0;
        }
        if(argc==6 && std::string(argv[2])=="--replace") {
            auto audio=esx::WavAudio::load(std::filesystem::u8path(argv[3]));
            for(const auto& s:doc.samples()) if(s.slot()==argv[4]) {
                bool changed=doc.replaceWav(s.number,std::move(audio));
                doc.saveCopy(std::filesystem::u8path(argv[5]));
                std::cout << "replaced=" << argv[4] << " changed=" << changed << '\n'; return 0;
            }
            throw std::runtime_error("Lo slot da sostituire non contiene un campione.");
        }
        if(argc==7 && std::string(argv[2])=="--import") {
            auto audio=esx::WavAudio::load(std::filesystem::u8path(argv[3]));
            std::string slot=argv[4]; int number=-1;
            if(slot!="auto") {
                bool stereo=slot.size()==4 && slot.back()=='S';
                auto digits=stereo?slot.substr(0,3):slot;
                if(digits.size()!=3 || digits.find_first_not_of("0123456789")!=std::string::npos) throw std::runtime_error("Slot non valido: usa 000–255, 000S–127S oppure auto.");
                number=std::stoi(digits)+(stereo?256:0);
                if((stereo && std::stoi(digits)>127) || (!stereo && number>255) || stereo!=(audio.channels==2)) throw std::runtime_error("Slot non compatibile con il WAV.");
            }
            int imported=doc.importWav(std::move(audio),argv[5],number);
            doc.saveCopy(std::filesystem::u8path(argv[6]));
            std::cout << "imported_number=" << imported << '\n'; return 0;
        }
        if(argc==4 && std::string(argv[2])=="--save-copy") {
            doc.saveCopy(std::filesystem::u8path(argv[3]));
            std::cout << "saved_copy=1\n"; return 0;
        }
        if(argc==6 && std::string(argv[2])=="--rename") {
            for(std::size_t i=0;i<doc.samples().size();++i) if(doc.samples()[i].slot()==argv[3]) {
                doc.renameSample(i,argv[4]); doc.saveCopy(std::filesystem::u8path(argv[5]));
                std::cout << "renamed=" << argv[3] << '\n'; return 0;
            }
            throw std::runtime_error("Slot campione non trovato.");
        }
        if (argc==5 && std::string(argv[2])=="--wav") {
            auto outPath=std::filesystem::u8path(argv[4]);
            if (std::filesystem::absolute(outPath).lexically_normal()==std::filesystem::absolute(path).lexically_normal()
                || (std::filesystem::exists(outPath) && std::filesystem::equivalent(outPath,path))
                || outPath.extension()==".esx") throw std::runtime_error("L'export WAV non può sovrascrivere un file ESX.");
            if (std::filesystem::exists(outPath)) throw std::runtime_error("Il file WAV di destinazione esiste già.");
            for (const auto& s:doc.samples()) if (s.slot()==argv[3]) {
                auto wav=doc.wav(s); std::ofstream out(outPath,std::ios::binary);
                out.write(reinterpret_cast<const char*>(wav.data()),wav.size());
                if (!out) throw std::runtime_error("Esportazione WAV non riuscita.");
                std::cout << "exported=" << s.slot() << '\n'; return 0;
            }
            throw std::runtime_error("Slot campione non trovato.");
        }
        if(argc!=2) throw std::runtime_error("Argomenti non validi: usa --wav, --save-copy, --rename, --import, --replace, --delete, --copy oppure --move (anche con -preview).");
        for (const auto& s:doc.samples())
            std::cout << s.slot() << '\t' << s.name << '\t' << s.rate << '\t' << s.frames << '\t'
                      << s.seconds() << '\t' << s.patterns.size() << '\n';
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** wideArgs) {
    try {
        // Windows supplies UTF-16 arguments; the shared CLI accepts UTF-8.
        // Narrow main() arguments depend on the machine's legacy code page.
        std::vector<std::string> storage;
        storage.reserve(argc);
        for(int i=0;i<argc;++i) storage.push_back(std::filesystem::path(wideArgs[i]).u8string());
        std::vector<char*> args;
        args.reserve(argc+1);
        for(auto& argument:storage) args.push_back(argument.data());
        args.push_back(nullptr);
        return inspectMain(argc,args.data());
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
#else
int main(int argc, char** argv) { return inspectMain(argc,argv); }
#endif
