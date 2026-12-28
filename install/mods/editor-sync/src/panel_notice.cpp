#include "panel.h"

namespace panel
{
constexpr uint64_t SHOWN_FOR = 8000;

lobby::OfferPtr Panel::NewOffer() const
{
    for (auto& o : lobby.Offers())
        if (!told.count(o.second) && (!synced.count(o.first) || autoTried.count(o.second))) return o.second;
    return nullptr;
}

Panel::Request Panel::Wanted() const
{
    const lobby::Force& f = lobby.Current();
    if (f.phase == lobby::Phase::Voting && !f.mine && f.own == lobby::Vote::Waiting) return {About::Vote, f.offer};
    if (now < flashUntil) return {About::Flash, nullptr};
    if (working) return {};
    if (f.phase == lobby::Phase::Apply && !f.mine && !told.count(f.offer)) return {About::Steps, f.offer};
    if (lobby::OfferPtr fresh = NewOffer()) return {About::Offer, fresh};
    return {};
}

/* A vote stays up, as the others wait for it. The rest goes by itself, once each: it waits on LOBBY. */
void Panel::PickNotice()
{
    auto prune = [this](std::set<lobby::OfferPtr>& of) {
        for (auto it = of.begin(); it != of.end();)
        {
            auto still = lobby.Offers().find((*it)->from);
            bool there = *it == lobby.Current().offer || (still != lobby.Offers().end() && still->second == *it);
            if (there) ++it; else it = of.erase(it);
        }
    };
    prune(told);
    prune(autoTried);
    /* what comes while the panel is open is seen there */
    if (open) for (Request r = Wanted(); r.about == About::Steps || r.about == About::Offer; r = Wanted()) told.insert(r.offer);
    Request next = open ? Request() : Wanted();
    if (next.about != shown.about || next.offer != shown.offer) { shown = next; shownSince = now; }
    if ((shown.about != About::Steps && shown.about != About::Offer) || now - shownSince < SHOWN_FOR) return;
    told.insert(shown.offer);
    shown = Request();
}

bool Panel::WantsNotice() const { return shown.about != About::Nothing; }

void Panel::DrawNotice(const HfDraw& d)
{
    std::string text;
    if (shown.about == About::Vote) text = shown.offer->name + " wants everyone to use their settings. F7 to answer";
    else if (shown.about == About::Steps) text = "Everyone agreed to " + shown.offer->name + "'s settings. F7 for the steps";
    else if (shown.about == About::Flash) text = flash;
    else if (shown.about == About::Offer) text = shown.offer->name + " sent editor changes. F7 to review";
    if (text.empty()) return;
    const ui::Theme look;
    const float size = 17, h = 42;
    float w = d.text_width(text.c_str(), size, HF_FACE_BODY) + 48, x = (d.width - w) / 2;
    d.rect(x, 24, x + w, 24 + h, look.panelAlt, look.gold, 1);
    d.text(d.width / 2, 24 + h / 2, text.c_str(), size, HF_FACE_BODY, HF_ALIGN_CENTRE, look.text);
}
} // namespace panel
