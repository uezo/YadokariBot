#pragma once

#include "Language.h"
#include "Targets.h"
#include "Trim.h"
#include "Volume.h"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace stick {
struct Item {
    Text label;
    const char* command;
    uint32_t color = 0;
};

// Shared TX also carries non-LED frames (nullopt). A PIX frame can report
// a menu index, a custom pattern (-1), or a write error (-2).
std::optional<int> ledIndex(const char* data, size_t size);

class Menu {
public:
    enum class Page { Closed, Categories, Motion, Face, Led, Volume, Network, Trim, Language, Calibrate, Robots,
                      LegAngle };
    enum class Notice { None, Sent, Failed, Offline, Saved, SaveFailed };
    Page page() const { return page_; }
    bool open() const { return page_ != Page::Closed; }
    int count() const;
    int selection() const { return cursor_[static_cast<int>(page_)]; }
    Text title() const;
    const Item& row(int i) const;
    const Targets& targets() const { return targets_; }
    Targets& targets() { return targets_; }
    const Volume& volume() const { return volume_; }
    Volume& volume() { return volume_; }
    const Trim& trim() const { return trim_; }
    Trim& trim() { return trim_; }
    bool viewingTrim() const { return page_ == Page::Trim || page_ == Page::LegAngle; }
    void resetTrim();
    Language language() const { return language_; }
    void setLanguage(Language language);
    std::optional<Language> takeLanguageRequest();
    void languageSaved(bool ok) { notice_ = ok ? Notice::Saved : Notice::SaveFailed; }
    Notice notice() const { return notice_; }
    void failed() { notice_ = Notice::Failed; }
    void enter(int vertical);
    void close();
    void back(int vertical);
    void navigate(uint32_t now, int vertical);
    const char* confirm(uint32_t now, int vertical, bool linked);
private:
    void change(Page next, int vertical);
    int cursor_[static_cast<int>(Page::LegAngle) + 1]{};
    Targets targets_{};
    Volume volume_{};
    Trim trim_{};
    Language language_ = Language::English;
    std::optional<Language> languageRequest_;
    Page page_ = Page::Closed;
    Notice notice_ = Notice::None;
    uint32_t noticeSince_ = 0, repeatAt_ = 0;
    int held_ = 0;
    bool waitCenter_ = false;
};
}  // namespace stick
