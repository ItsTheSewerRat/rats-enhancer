// SPDX-License-Identifier: MIT
void CheckCenterPercent() {
    using namespace silverpalace::sound;
    UserBank bank(12345);
    auto actor=[&](Id id,Id parent,bool custom) {
        bank.Object(7,39+(custom ? 5 : 0),id);
        bank.Zero(4);
        bank.Word(parent ? 0u : 400u);
        bank.Word(parent);
        bank.Zero(1);
        bank.bytes.push_back(custom);
        if (custom) { bank.bytes.push_back(0x29); bank.Float(35.f); }
        bank.Zero(1);
        bank.bytes.push_back(custom);
        bank.Zero(15); // auxiliary sends, advanced settings, states and RTPC count
        bank.Word(0);
    };
    actor(100,0,true);
    actor(200,100,false);
    actor(300,100,true);
    bank.Finish();
    const auto source=bank.bytes;
    CenterBank prepared;
    assert(prepared.Prepare(bank.bytes) && bank.bytes==source);
    assert((prepared.owners==std::vector<Id>{100,300}));
    assert(prepared.bytes.size()==source.size()+2*CenterBank::curve_bytes);
    assert(!CenterBank{}.Prepare(prepared.bytes)); // no duplicate property curves
    for (size_t size=0;size<source.size();++size)
        assert(!CenterBank{}.Prepare(Bytes(source).first(size)));
    bank.Word(0x41544144); bank.Word(0);
    assert(!CenterBank{}.Prepare(bank.bytes));
    // A large unrelated object precedes more than sixteen positioning owners.
    bank=UserBank(12345);
    bank.Object(1,65540,999);
    bank.Zero(65536);
    for (Id i=1;i<=64;++i) actor(i,0,true);
    bank.Finish();
    CenterBank many;
    assert(many.Prepare(bank.bytes) && many.owners.size()==64);
    assert(many.bytes.size()==bank.bytes.size()+64*CenterBank::curve_bytes);
    assert(many.bytes.capacity()<=many.bytes.size()+1024);
    assert(!CenterBank{}.Prepare(many.bytes));
    Catalog expanded;
    assert(expanded.Read(Hierarchy(many.bytes)));
    for (Id i=1;i<=64;++i) assert(expanded.nodes.at(i).center==35.f);
    Catalog catalog;
    assert(catalog.Read(Hierarchy(prepared.bytes)));
    catalog.nodes[400].type=8;
    assert(catalog.PositionOwner(200)==100 && catalog.PositionOwner(300)==300);
    assert(catalog.nodes.at(100).center==35.f);
    assert(catalog.PositionOwner(500)==0);
    Mix mix,saved;
    mix.centers={{400,60},{300,0}};
    mix.channels.movie=70;
    assert(saved.Decode(mix.Encode()) && saved==mix);
    const auto text=mix.Encode();
    assert(!saved.Decode(text.substr(0,text.rfind(' '))+" 101") && saved==mix);
    assert(!saved.Decode(text+" 401 1") && saved==mix);
    assert(saved.Decode(Mix{}.Encode()) && saved.centers.empty());

    static std::map<Id,float> values;
    Engine api;
    api.initialized=[] { return true; };
    api.set_rtpc=[](Id param,float value,uint64_t object,int ms,int curve,bool bypass) {
        assert(object==UINT64_MAX && !ms && curve==4 && bypass);
        values[param]=value;
        return 1;
    };
    api.reset_rtpc=[](Id param,uint64_t,int,int,bool) { return values.erase(param)==1 ? 1 : 0; };
    CenterControls centers;
    centers.owners.insert(prepared.owners.begin(),prepared.owners.end());
    centers.Apply(api,catalog,mix.centers);
    assert(values.at(CenterBank::Parameter(100))==61.f && values.at(CenterBank::Parameter(300))==1.f);
    mix.centers.erase(300);
    centers.Apply(api,catalog,mix.centers);
    assert(values.at(CenterBank::Parameter(300))==61.f);
    centers.Apply(api,catalog,{});
    assert(values.empty() && centers.applied.empty() && !centers.retry);
}

void CheckChannels(const silverpalace::sound::Catalog& bank) {
    using namespace silverpalace::sound;
    CheckCenterPercent();
    constexpr uint32_t stereo=0x3102, surround=0x60f106;
    static_assert(Channels::Mask(surround)==0x60f && Channels::Mask(0x63f108)==0x63f);
    static_assert(!Channels::Mask(0x60f105) && !Channels::Mask(0x60f206) && !Channels::Mask(0x3f106));
    Mix mix=Legacy{}.Convert(), saved;
    auto& settings=mix.channels;
    settings.dialogue=50;
    settings.movie=100;
    settings.volume[0]=25;
    settings.volume.back()=0;
    assert(saved.Decode(mix.Encode()) && saved==mix);
    const auto text=mix.Encode();
    assert(!saved.Decode(text.substr(0,text.rfind(' '))+" 101") && saved==mix);
    assert(saved.Decode(Mix{}.Encode()) && saved.channels==ChannelSettings{});

    static uint32_t config=surround;
    static std::map<Id,ChannelApi::MatrixCallback> callbacks;
    static ChannelApi::PeakCallback output=nullptr, master=nullptr;
    static Id effect=0, reject=0;
    static Channels channels;
    Engine api;
    api.initialized=[] { return true; };
    api.channels.configuration=[](uint32_t* result,uint64_t device) {
        assert(!device);
        *result=config;
        return result;
    };
    api.channels.volume=[](Id bus,ChannelApi::MatrixCallback callback,void* cookie) {
        assert(bus!=ShortId("VO_External_3D") && bus!=Channels::master);
        if (reject==bus) return 15;
        if (callback) {
            assert(cookie==&channels && !callbacks.contains(bus));
            callbacks[bus]=callback;
        } else assert(!cookie && callbacks.erase(bus)==1);
        return 1;
    };
    api.channels.output_meter=[](uint64_t device,ChannelApi::PeakCallback cb,uint8_t flags,void* cookie) {
        assert(!device && flags==bool(cb) && cookie==(cb ? &channels : nullptr));
        output=cb;
        return 1;
    };
    api.channels.bus_meter=[](Id bus,ChannelApi::PeakCallback cb,uint8_t flags,void* cookie) {
        assert(bus==Channels::master && flags==bool(cb) && cookie==(cb ? &channels : nullptr));
        master=cb;
        return 1;
    };
    api.set_effect=[](Id bus,uint32_t slot,Id fx) {
        assert(bus==ShortId("VO_External_2D") && !slot && (!fx || fx==Channels::unity_gain));
        effect=fx;
        return 1;
    };
    channels.Refresh(api,bank,{},1);
    assert(callbacks.empty() && !output && !master);
    channels.visible_until=3000;
    channels.Refresh(api,bank,settings,100);
    assert(!channels.error && callbacks.size()==5 && effect && output && !master);
    channels.Refresh(api,bank,settings,650);
    assert(!output && master);
    float samples[]{.2f,.3f,.6f,0.f,.1f,.8f};
    ChannelApi::Meter meter{samples};
    ChannelApi::LevelsInfo info{&channels,0,&meter,config};
    master(&info);
    samples[2]=.1f;
    master(&info);
    assert(channels.received && channels.peaks[2]==.6f && channels.peaks[5]==.8f);

    std::array<float,48> rows{};
    for (unsigned i=0;i<6;++i) rows[i*9]=1.f;
    const auto unity=rows;
    ChannelApi::Matrix matrix{&channels,0,0,0,rows.data(),config,config};
    const auto dialogue=callbacks.at(ShortId("VO_External_2D"));
    const auto movie=callbacks.at(ShortId("VO_Movie"));
    const auto trim=callbacks.at(ShortId("Passthrough Mix"));
    // Wwise can hand back the same matrix every block. No cumulative gain.
    for (int i=0;i<50;++i) dialogue(&matrix);
    assert(rows[0]==.5f && rows[9]==.5f && rows[2]==.25f && rows[10]==.25f);
    assert(rows[18]==1.f && rows[27]==1.f && rows[45]==1.f);
    rows=unity;
    movie(&matrix);
    assert(rows[0]==0.f && rows[2]==.5f && rows[10]==.5f && rows[18]==1.f);
    rows=unity;
    for (int i=0;i<50;++i) trim(&matrix);
    assert(rows[0]==.25f && rows[9]==1.f && rows[36]==1.f && rows[45]==0.f);
    channels.Refresh(api,bank,{},700);
    trim(&matrix);
    assert(rows==unity);
    for (int i=0;i<2;++i) {
        rows[0]=0.f;
        rows[2]=.5f;
        movie(&matrix);
        assert(rows==unity);
    }
    dialogue(&matrix);
    channels.Refresh(api,bank,{},850);
    assert(callbacks.empty() && !effect && !channels.error);

    config=stereo;
    reject=ShortId("Auxiliary");
    channels.Refresh(api,bank,settings,1500);
    assert(!channels.active && !effect && channels.error && output && !master);
    output(&info);
    assert(!channels.received);
    info.config=config;
    output(&info);
    assert(channels.received && channels.peaks[0]==.2f && channels.peaks[1]==.3f && channels.peaks[2]==0.f);
    reject=0;
    channels.Refresh(api,bank,settings,2100);
    assert(!channels.error && callbacks.size()==3 && channels.active==Channels::trims && output && !master);
    trim(&matrix); // Old layout does not match the output.
    assert(rows==unity);
    matrix.input=matrix.output=stereo;
    trim(&matrix);
    assert(rows[0]==.25f && rows[9]==1.f && rows[45]==1.f);
    channels.Refresh(api,bank,{},3100);
    trim(&matrix);
    assert(!output && !master && rows==unity);
    channels.Stop(api,bank);
    assert(callbacks.empty() && !channels.active && !effect);
}
