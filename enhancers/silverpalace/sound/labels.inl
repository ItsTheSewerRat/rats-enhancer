// SPDX-License-Identifier: MIT
// Called by the overlay, outside Wwise callbacks. Workers own their immutable
// input and publish one result. No references into the live catalog escape.
struct NameJob {
    sound::BusTree buses;
    std::unique_ptr<ui_capture::Session> session;
    std::shared_ptr<const sound::Names> previous;
    std::shared_ptr<sound::Names> result;
    std::atomic<bool> done=false;
    size_t events=0;
    bool scanned=false;
    size_t audio_signature=0, previous_signature=0;
    bool same_tree=false;

    void Run() {
        sound::Resolver resolver(buses);
        std::filesystem::path path;
        wchar_t directory[MAX_PATH]{};
        const auto count=GetEnvironmentVariableW(L"LOCALAPPDATA",directory,MAX_PATH);
        const bool routed=std::any_of(buses.begin(),buses.end(),[](auto p){return p.second!=0;});
        if (count && count<MAX_PATH) {
            path=std::filesystem::path(directory)/L"RatsEnhancer"/L"SilverPalace"/L"wwise-names.txt";
            std::ifstream cache(path,std::ios::binary);
            if (cache && cache.seekg(0,std::ios::end).tellg()<=4*1024*1024) {
                cache.seekg(0);
                sound::Id id=0,parent=0;
                std::string name;
                while (cache>>id>>parent && cache.get()==' ' && std::getline(cache,name))
                    if (buses.contains(id) && buses.at(id)==parent && sound::Resolver::Valid(name) && sound::ShortId(name)==id)
                        resolver.matches.emplace(id,name);
            }
        }
        if (previous) for (auto [id,parent]:buses)
            if (auto it=previous->find(id);it!=previous->end() && !it->second.empty()) resolver.matches.try_emplace(id,it->second);
        const auto cached=resolver.matches.size();
        // Only audio strings enter the resolver. A package path can retain a
        // full event suffix even when the short FName has a numeric instance.
        if (session) scanned=session->VisitNames([&](std::string_view value) {
            if (value.starts_with("AKE_") || value.starts_with("Parameter_") || value.starts_with("RTPC_")
                || value.find("/WwiseAudio/")!=value.npos)
                resolver.Observe(value);
        });
        events=resolver.exact.size();
        // Event banks can arrive without new strings. Avoid repeating candidate
        // generation or invalidating the browser when the inputs are identical.
        for (const auto& [id,name]:resolver.exact) audio_signature+=id;
        if (scanned && events && same_tree && audio_signature==previous_signature) return;
        if (scanned && events && resolver.matches.size()!=buses.size())
            result=std::make_shared<sound::Names>(resolver.Resolve());
        else {
            resolver.matches.merge(resolver.exact);
            result=std::make_shared<sound::Names>(std::move(resolver.matches));
        }
        if (previous) for (const auto& [id,name]:*previous)
            if (!buses.contains(id) && !resolver.conflicts.contains(id)) result->try_emplace(id,name);
        // An event-only snapshot lacks parent IDs. Never replace a complete
        // routing cache with a partial one or persist an ambiguous flat match.
        if (path.empty() || !events || !scanned || !routed || cached==buses.size()) return;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(),ec);
        auto tmp=path;
        tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        if (!out) return;
        for (auto [id,parent]:buses) if (auto it=result->find(id);it!=result->end())
            out<<id<<' '<<parent<<' '<<it->second<<'\n';
        out.close();
        if (!out || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
            std::filesystem::remove(tmp,ec);
    }

    static void CALLBACK Work(PTP_CALLBACK_INSTANCE,void* context) {
        std::unique_ptr<std::shared_ptr<NameJob>> keep(static_cast<std::shared_ptr<NameJob>*>(context));
        auto& job=**keep;
        try { job.Run(); } catch (...) { job.result.reset(); }
        job.done.store(true,std::memory_order_release);
    }
};
