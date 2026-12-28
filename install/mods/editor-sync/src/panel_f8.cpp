#include "panel.h"

namespace panel
{
/* Counted again every few seconds: the player may go on editing while the others answer. */
void Panel::CountLoss()
{
    if (now < lossAt || working || reading) return;
    lossAt = now + 3000;
    lobby::OfferPtr asked = shown.offer;
    reading = true;
    Read([this, asked](bool ok, const std::string&) {
        reading = false;
        if (!ok || shown.offer != asked) return;
        size_t lost = 0;
        for (auto& own : mine.fields)
        {
            auto theirs = asked->fields.find(own.first);
            lost += theirs == asked->fields.end() || !preset::SameValue(theirs->second.value, own.second.value);
        }
        size_t gone = mine.leftOut.size();
        if (gone > 0) loss = "You would lose " + Count(lost + gone, "change") + ", " + std::to_string(gone) + " for good (no backup). ";
        else loss = lost == 0 ? ". You lose nothing" : ". You would lose " + Count(lost, "change");
    });
}

lobby::OfferPtr Panel::NewOffer() const
{
    for (auto& o : lobby.Offers())
        if (!later.count(o.second) && (!trusted.count(o.first) || autoTried.count(o.second))) return o.second;
    return nullptr;
}

Panel::Request Panel::Wanted() const
{
    const lobby::Force& f = lobby.Current();
    if (f.phase == lobby::Phase::Voting && !f.mine && f.own == lobby::Vote::Waiting) return {About::Vote, f.offer};
    if (now < flashUntil) return {About::Flash, nullptr};
    if (working) return {};
    if (f.phase == lobby::Phase::Apply && !f.mine) return {About::Steps, f.offer};
    if (lobby::OfferPtr fresh = NewOffer()) return {About::Offer, fresh};
    return {};
}

editor_link::Bar Panel::BarOf(const Request& r) const
{
    switch (r.about)
    {
    case About::Vote:
        /* F8 cuts a long line at its end, so what is lost for good comes first */
        if (!loss.empty() && loss[0] != '.') return {shownId, loss + r.offer->name + " asks to force-apply their settings", "AGREE", "REFUSE", false};
        return {shownId, r.offer->name + " asks to replace everyone's F8 changes with theirs" + loss, "AGREE", "REFUSE", false};
    case About::Steps: return {shownId, r.offer->name + "'s settings could not be applied for you", "STEPS", "", true};
    case About::Flash: return {shownId, flash, "", "", false};
    case About::Offer: return {shownId, r.offer->name + " sent " + Count(r.offer->fields.size(), "change") + (r.offer->note.empty() ? "" : ", \"" + r.offer->note + "\"") +
        ". REVIEW closes F8 and keeps what you staged", "REVIEW", "LATER", true};
    default: return {shownId, "", "", "", false};
    }
}

void Panel::Pressed(const Request& r, bool yes)
{
    editor_link::Bar bar = BarOf(r);
    Log((yes ? bar.yes : bar.no) + " pressed in F8");
    if (r.about == About::Vote && yes && !mine.leftOut.empty() && loss.empty()) { Log("not agreed yet: what it costs is not on the screen"); return; }
    if (r.about == About::Vote) { lobby.Answer(yes); return; }
    if (r.about == About::Offer && !yes) { later.insert(r.offer); return; }
    if (!yes) return;
    if (r.about == About::Offer) StartReview(r.offer);
    if (r.about == About::Steps) { importForce = true; Go(View::Next); }
    openAsked = true;
}

/* The request, in F8 while that is open. */
void Panel::AskInEditor()
{
    auto prune = [this](std::set<lobby::OfferPtr>& of) {
        for (auto it = of.begin(); it != of.end();)
        {
            auto still = lobby.Offers().find((*it)->from);
            if (still != lobby.Offers().end() && still->second == *it) ++it; else it = of.erase(it);
        }
    };
    prune(later);
    prune(autoTried);
    Request next = open ? Request() : Wanted();
    if (next.about != shown.about || next.offer != shown.offer) { shown = next; shownId++; loss.clear(); lossAt = 0; }
    if (next.about == About::Vote && inEditor) CountLoss();
    int pressed;
    inEditor = link.ShowBar(BarOf(next), &pressed);
    if (pressed != 0) Pressed(next, pressed == 1);
}

bool Panel::WantsNotice() const { return !inEditor && Wanted().about != About::Nothing; }

void Panel::DrawNotice(const HfDraw& d)
{
    /* F8 may keep F7 for itself while it is open, and an editor without a bar cannot ask there */
    std::string key = link.Found() ? ". F7 " : ". Close F8, then F7 ", text;
    Request r = Wanted();
    if (r.about == About::Vote) text = r.offer->name + " asks to force-apply their settings" + key + "to answer";
    else if (r.about == About::Steps) text = "Everyone agreed to " + r.offer->name + "'s settings" + key + "for the steps";
    else if (r.about == About::Flash) text = flash;
    else if (r.about == About::Offer) text = r.offer->name + " sent editor changes" + key + "to review";
    if (text.empty()) return;
    editor_link::Theme look = link.Look();
    float size = 17 * look.scale, h = 42 * look.scale;
    float w = d.text_width(text.c_str(), size, HF_FACE_BODY) + 48, x = (d.width - w) / 2;
    d.rect(x, 24, x + w, 24 + h, look.panelAlt, look.gold, 1);
    d.text(d.width / 2, 24 + h / 2, text.c_str(), size, HF_FACE_BODY, HF_ALIGN_CENTRE, look.text);
}
} // namespace panel
