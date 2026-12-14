#include "midi.hpp"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <stdexcept>
#include <thread>

#include <pthread.h>

// The packet-list API is deprecated in favour of Universal MIDI Packets but
// still delivers MIDI 1.0 byte streams, which is what the ESX-1 speaks.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace esx::hw {

struct MidiLink::State {
    MIDIClientRef client = 0;
    MIDIPortRef input = 0, output = 0;
    MIDIEndpointRef source = 0, destination = 0;          // real endpoints
    MIDIEndpointRef virtualSource = 0, virtualDestination = 0;
    // Filled by CoreMIDI's thread, which must return quickly: it only
    // copies bytes. Messages are assembled by the reading thread.
    std::mutex mutex;
    std::condition_variable arrived;
    Bytes incoming;
    std::atomic<std::size_t> bytes{0};
    std::chrono::steady_clock::time_point lastByte{};
    // Reading thread only.
    std::deque<Bytes> messages;
    SysexAssembler assembler;

    void read(const MIDIPacketList* list) {
        const MIDIPacket* packet = &list->packet[0];
        std::lock_guard<std::mutex> lock(mutex);
        for (UInt32 i = 0; i < list->numPackets; ++i) {
            std::size_t useful = 0;
            for (UInt16 b = 0; b < packet->length; ++b) useful += packet->data[b] < 0xf8;
            if (useful) { bytes += useful; lastByte = std::chrono::steady_clock::now(); }
            incoming.insert(incoming.end(), packet->data, packet->data + packet->length);
            packet = MIDIPacketNext(packet);
        }
        arrived.notify_all();
    }
};

namespace {

void readProc(const MIDIPacketList* list, void* state, void*) { static_cast<MidiLink::State*>(state)->read(list); }

void require(OSStatus status, const char* what) {
    if (status != noErr) throw std::runtime_error(std::string(what) + " (CoreMIDI " + std::to_string(status) + ").");
}

std::string name(MIDIEndpointRef endpoint) {
    CFStringRef text = nullptr;
    if (MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &text) != noErr || !text) return "?";
    char buffer[512];
    const bool ok = CFStringGetCString(text, buffer, sizeof buffer, kCFStringEncodingUTF8);
    CFRelease(text);
    return ok ? buffer : "?";
}

CFStringRef cf(const std::string& text) { return CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

template <class Count, class Get>
MIDIEndpointRef find(const std::string& wanted, Count count, Get get, const char* kind) {
    std::vector<std::pair<MIDIEndpointRef, std::string>> exact, partial;
    for (ItemCount i = 0; i < count(); ++i) {
        const auto e = get(i);
        const auto n = name(e);
        if (n == wanted) exact.emplace_back(e, n);
        else if (lower(n).find(lower(wanted)) != std::string::npos) partial.emplace_back(e, n);
    }
    const auto& found = exact.empty() ? partial : exact;
    if (found.size() == 1) return found[0].first;
    std::string message = found.empty() ? std::string("Nessuna porta MIDI di ") + kind + " contiene \"" + wanted + "\"."
                                        : std::string("Più porte MIDI di ") + kind + " contengono \"" + wanted + "\":";
    for (const auto& f : found) message += "\n  " + f.second;
    throw std::runtime_error(message + "\nUsa il comando ports per l'elenco.");
}

}  // namespace

std::vector<std::string> midiSources() {
    std::vector<std::string> out;
    for (ItemCount i = 0; i < MIDIGetNumberOfSources(); ++i) out.push_back(name(MIDIGetSource(i)));
    return out;
}

std::vector<std::string> midiDestinations() {
    std::vector<std::string> out;
    for (ItemCount i = 0; i < MIDIGetNumberOfDestinations(); ++i) out.push_back(name(MIDIGetDestination(i)));
    return out;
}

MidiLink::MidiLink() : state_(std::make_unique<State>()) {
    CFStringRef client = cf("Open Electribe hardware test");
    const auto status = MIDIClientCreate(client, nullptr, nullptr, &state_->client);
    CFRelease(client);
    require(status, "Impossibile aprire CoreMIDI");
}

MidiLink::~MidiLink() {
    if (state_->client) MIDIClientDispose(state_->client);
}

std::unique_ptr<MidiLink> MidiLink::device(const std::string& wanted) {
    std::unique_ptr<MidiLink> link(new MidiLink);
    auto& s = *link->state_;
    s.source = find(wanted, MIDIGetNumberOfSources, MIDIGetSource, "ingresso");
    s.destination = find(wanted, MIDIGetNumberOfDestinations, MIDIGetDestination, "uscita");
    link->inputName_ = name(s.source);
    link->outputName_ = name(s.destination);
    CFStringRef in = cf("in"), out = cf("out");
    auto status = MIDIInputPortCreate(s.client, in, readProc, &s, &s.input);
    if (status == noErr) status = MIDIOutputPortCreate(s.client, out, &s.output);
    CFRelease(in);
    CFRelease(out);
    require(status, "Impossibile creare le porte MIDI");
    require(MIDIPortConnectSource(s.input, s.source, nullptr), "Impossibile ascoltare la porta MIDI");
    return link;
}

std::unique_ptr<MidiLink> MidiLink::virtualPorts(const std::string& portName) {
    std::unique_ptr<MidiLink> link(new MidiLink);
    auto& s = *link->state_;
    CFStringRef n = cf(portName);
    auto status = MIDISourceCreate(s.client, n, &s.virtualSource);
    if (status == noErr) status = MIDIDestinationCreate(s.client, n, readProc, &s, &s.virtualDestination);
    CFRelease(n);
    require(status, "Impossibile creare le porte MIDI virtuali");
    link->inputName_ = link->outputName_ = portName;
    return link;
}

void MidiLink::send(const Bytes& message) {
    if (message.empty()) return;
    auto& s = *state_;
    MIDIEntityRef entity = 0;
    const bool hardware = !s.virtualSource && MIDIEndpointGetEntity(s.destination, &entity) == noErr && entity;
    // Virtual ports (the emulator): packet lists of 1 KB packets, at most
    // 64 KB each (CoreMIDI truncates larger lists), back to back: pausing
    // makes CoreMIDI drop an exclusive message that takes more than about
    // a second. A real interface: 256-byte packets paced below the MIDI
    // rate of 3125 bytes/s. MIDISendSysex is not used: in the loopback test
    // replies sent after it were lost.
    const std::size_t packetBytes = hardware ? 256 : 1024, listBytes = hardware ? 256 : 60 * 1024;
    constexpr double bytesPerSecond = 2800;
    std::vector<Byte> buffer(64 * 1024);
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t at = 0; at < message.size();) {
        auto* list = reinterpret_cast<MIDIPacketList*>(buffer.data());
        auto* packet = MIDIPacketListInit(list);
        for (std::size_t used = 0; at < message.size() && used < listBytes;) {
            const auto n = std::min(packetBytes, message.size() - at);
            packet = MIDIPacketListAdd(list, buffer.size(), packet, 0, n, message.data() + at);
            if (!packet) throw std::runtime_error("Pacchetto MIDI troppo grande.");
            at += n;
            used += n;
        }
        if (s.virtualSource) require(MIDIReceived(s.virtualSource, list), "Invio sulla porta virtuale non riuscito");
        else require(MIDISend(s.output, s.destination, list), "Invio MIDI non riuscito");
        if (hardware && at < message.size())
            std::this_thread::sleep_until(start + std::chrono::microseconds(std::int64_t(double(at) / bytesPerSecond * 1e6)));
    }
}

void MidiLink::sendAt(const Bytes& message, std::uint64_t hostTime) {
    auto& s = *state_;
    Byte buffer[256];
    if (message.empty() || message.size() > 64) throw std::runtime_error("Messaggio MIDI temporizzato troppo lungo.");
    auto* list = reinterpret_cast<MIDIPacketList*>(buffer);
    auto* packet = MIDIPacketListInit(list);
    packet = MIDIPacketListAdd(list, sizeof buffer, packet, hostTime, message.size(), message.data());
    if (!packet) throw std::runtime_error("Pacchetto MIDI troppo grande.");
    if (s.virtualSource) require(MIDIReceived(s.virtualSource, list), "Invio sulla porta virtuale non riuscito");
    else require(MIDISend(s.output, s.destination, list), "Invio MIDI non riuscito");
}

std::optional<Bytes> MidiLink::receive(std::chrono::milliseconds first, std::chrono::milliseconds idle) {
    auto& s = *state_;
    const auto start = std::chrono::steady_clock::now();
    Bytes taken;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            taken.swap(s.incoming);
            s.incoming.clear();
        }
        for (auto& m : s.assembler.feed(taken.data(), taken.size())) s.messages.push_back(std::move(m));
        taken.clear();
        if (!s.messages.empty()) {
            auto m = std::move(s.messages.front());
            s.messages.pop_front();
            return m;
        }
        std::unique_lock<std::mutex> lock(s.mutex);
        if (!s.incoming.empty()) continue;
        const auto now = std::chrono::steady_clock::now();
        const bool started = s.lastByte > start || s.assembler.pending() > 0;
        if (started ? now - s.lastByte > idle : now - start > first) return std::nullopt;
        if (pthread_main_np()) {
            // On the main thread let CoreMIDI deliver its notifications.
            lock.unlock();
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
        } else {
            s.arrived.wait_for(lock, std::chrono::milliseconds(50));
        }
    }
}

std::size_t MidiLink::received() const { return state_->bytes; }

std::size_t MidiLink::pending() const { return state_->assembler.pending(); }

}  // namespace esx::hw
