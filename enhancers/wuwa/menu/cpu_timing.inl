// SPDX-License-Identifier: MIT
void DrawCpuTimings() {
  namespace cpu=wuwa::cpu_timing;
  cpu::Poll();
  const bool running=cpu::enabled.load();
  ImGui::BeginDisabled(running);
  if(ImGui::Button(i18n::Label("Measure CPU (10 s)")))cpu::Start();
  ImGui::EndDisabled();
  ImGui::SetItemTooltip("%s",i18n::Tr("Waits 3 seconds, then measures for 10 seconds."));
  const auto session=cpu::capture.load();
  if(!session)return;
  if(ImGui::GetContentRegionAvail().x>ImGui::GetItemRectSize().x+ImGui::CalcTextSize(i18n::Tr("Copy results")).x+ImGui::GetStyle().FramePadding.x*2+ImGui::GetStyle().ItemSpacing.x)ImGui::SameLine();
  const bool copy=ImGui::Button(i18n::Label("Copy results"));
  ImGui::SetItemTooltip("%s",i18n::Tr("Copy the timing report to the clipboard."));
  const auto now=cpu::Now();
  if(now<session->begin)ImGui::Text(i18n::Tr("Starting in %.1f s. Close the overlay."),double(session->begin-now)/cpu::frequency);
  else if(now<session->end)ImGui::Text(i18n::Tr("Measuring: %.1f s remaining"),double(session->end-now)/cpu::frequency);
  else ImGui::TextUnformatted(i18n::Tr("Measurement complete"));
  const double seconds=std::max(0.001,double(std::clamp(now,session->begin,session->end)-session->begin)/cpu::frequency);
  std::ostringstream report;
  if(copy) {
  report<<"WuWa Enhancer "<<rats::addon::version<<" CPU-side elapsed timings ("<<std::fixed<<std::setprecision(3)<<seconds<<" s)\n";
  report<<"UI visibility hooks: "<<ui_hook_status.load()<<"\n";
  report<<"Prompt discovery: "<<(wuwa::visibility_hook::discover_prompts.load()?"On":"Off")<<"\n";
  bool direct_story=false;
  {const std::lock_guard lock(probe::callback_mutex);direct_story=ui_layout.parent && ui_layout.item_class;}
  report<<"Direct story ownership: "<<(direct_story?"Ready":"Unavailable")<<"\n";
  report<<"Exclusive measured scopes; includes scheduling/lock waits. Not GPU time or a complete game CPU profile.\n";
  report<<"LGUI HDR compositing measures addon routing/lifetime segments, excluding original engine submission and GPU work. Camera hooks and FPS pacing waits excluded.\n";
  report<<"Feature\tTotal ms\tms/s\tAverage us\tPeak us\tSamples\n";
  }
  const float row_height=ImGui::GetTextLineHeightWithSpacing();
  const float height=std::clamp(ImGui::GetContentRegionAvail().y-row_height*5,row_height*4,row_height*12);
  const bool table=ImGui::BeginTable("cpuTimings",5,ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollX|ImGuiTableFlags_ScrollY|ImGuiTableFlags_NoSavedSettings,ImVec2(0,height));
  if(table) {
    float width=0;
    for(const char* name:cpu::names)width=std::max(width,ImGui::CalcTextSize(i18n::Tr(name)).x);
    ImGui::TableSetupColumn(i18n::Label("Feature"),ImGuiTableColumnFlags_WidthFixed,width+ImGui::GetStyle().CellPadding.x*2);
    for(const char* label:{"ms/s","Average us","Peak us","Samples"})ImGui::TableSetupColumn(i18n::Label(label),ImGuiTableColumnFlags_WidthFixed,
        std::max(ImGui::CalcTextSize(i18n::Tr(label)).x,ImGui::CalcTextSize(i18n::Tr("0000000.00")).x)+ImGui::GetStyle().CellPadding.x*2);
    ImGui::TableSetupScrollFreeze(1,1);
    ImGui::TableHeadersRow();
  }
  double total=0;
  for(size_t index=0;index<session->metrics.size();++index) {
    const auto& metric=session->metrics[index];
    const auto calls=metric.calls.load();
    const double ms=double(metric.ticks.load())*1000/cpu::frequency;
    const double peak=double(metric.maximum.load())*1000000/cpu::frequency;
    const double average=calls?ms*1000/calls:0;
    total+=ms;
    if(copy)report<<cpu::names[index]<<'\t'<<ms<<'\t'<<ms/seconds<<'\t'<<average<<'\t'<<peak<<'\t'<<calls<<'\n';
    if(table) {
      ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr(cpu::names[index]));
      ImGui::TableNextColumn();ImGui::Text(i18n::Tr("%.3f"),ms/seconds);
      ImGui::TableNextColumn();ImGui::Text(i18n::Tr("%.2f"),average);
      ImGui::TableNextColumn();ImGui::Text(i18n::Tr("%.2f"),peak);
      ImGui::TableNextColumn();ImGui::Text(i18n::Tr("%llu"),static_cast<unsigned long long>(calls));
    }
  }
  if(table)ImGui::EndTable();
  ImGui::Text(i18n::Tr("Measured total: %.3f ms/s"),total/seconds);
  ImGui::TextWrapped("%s",i18n::Tr("CPU-side elapsed time, including lock waits. Nested measurements are counted once. Not GPU time or a full game profile."));
  ImGui::TextWrapped("%s",i18n::Tr("LGUI HDR compositing measures addon CPU work, excluding original engine submission and GPU rendering. Camera hooks and FPS limiter waits are excluded."));
  if(copy)ImGui::SetClipboardText(report.str().c_str());
}
