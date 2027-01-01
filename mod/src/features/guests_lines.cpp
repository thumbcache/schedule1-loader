#include "guests_core.hpp"

namespace guests {
const std::vector<const char*>& linesOf(Line line) {
    static const std::vector<const char*> all[(int)Line::Count] = {
        {"Evening.", "First time here? Keep an eye on your chips.", "Quiet table so far.", "I give myself until midnight."},
        {"What a night. Do not wake me up.", "I should come here more often.", "The wheel likes me today."},
        {"Not now. I am losing.", "This place eats money.", "Do I look like I want to chat?"},
        {"You... I like you. You have a good face.", "Is the floor moving, or is it me?", "I can stop any time. Watch me."},
        {"Hey. No rush. No rush at all.", "Did you see how green that cloth is?", "I forgot what I bet on. It is fine."},
        {"I have a system. It works. It works every time.", "Is it hot in here? It is hot in here.", "Talk faster, the wheel is about to start."},
        {"The ball leaves a trail. Can you see it?", "All those numbers know each other.", "I have been looking at that lamp for a while."},
        {"They let anybody in these days.", "The stakes out there are for children.", "Discretion, please. We were never here."},
        {"There we go.", "I will take that.", "About time.", "Yes. Good."},
        {"Yes! Did you see that?", "That is how it is done!", "Pay up, my friend!", "I knew it. I knew it!"},
        {"Of course.", "Not again.", "One more.", "So close.", "Never my number."},
        {"Oh, come on!", "This wheel is crooked!", "Unbelievable!", "What the hell was that?", "Every damn time!"},
        {"That's it. I am done here.", "Keep my money. I am leaving!", "You will not see me again.", "To hell with this place."},
        {"I am fine. Totally fine.", "Who keeps moving the bar?", "Same again. No, a bigger one.", "Everything on... that one."},
        {"Heh. Heh heh.", "So smooth, that wheel.", "I could stand here all night."},
        {"Come on, come on, spin it.", "I can feel the next one.", "Next one. Next one. Next one."},
        {"It goes round, and round.", "The red is so red.", "Shh. Listen to the ball."},
        {"You are standing on my foot.", "Stop breathing down my neck!", "You brought me bad luck, you know that?", "Say that again."},
        {"Take it easy.", "Say what you want. I am staying.", "Back off, will you?", "You lost, not me. Deal with it."},
        {"Get out of my way!", "Hands off!"},
        {"Enough. You, outside.", "Take a walk. Now.", "Not in here, folks."},
        {"Break it up! Both of you!", "That's enough! Out!"},
        {"Closing time for you, friend. Go home.", "Up you get. Home."},
        {"You again? Leave something for the rest of us.", "Nobody wins that often. Nobody.", "What is your trick? Tell me."},
        {"Same again, please.", "One more of these.", "Something strong."},
        {"Now you are talking. Cheers!", "You are a good one. Cheers.", "I will not say no to that."},
        {"For me? You are all right.", "That goes straight on red.", "Much obliged."},
        {"Lovely. We never met.", "That will make the night better.", "Perfect. Not a word."},
        {"Here. You brought me luck. Take it, take it.", "I won, so you won. That is the rule."},
        {"Already? Fine.", "Good night, all.", "One more spin... no? All right."},
    };
    return all[(int)line];
}

static uint64_t roll(uint64_t& luck) {
    luck ^= luck << 13, luck ^= luck >> 7, luck ^= luck << 17;
    return luck;
}

std::string slurred(const std::string& text, float drunk, uint64_t& luck) {
    if (drunk < 0.45f) return text;
    std::string out;
    bool hiccup = false;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i], after = i + 1 < text.size() ? text[i + 1] : ' ';
        out += c;
        if (c == 's' && after == ' ' && roll(luck) % 100 < 45) out += 'h';
        if (std::string("aeou").find(c) != std::string::npos && isalpha((unsigned char)after) && roll(luck) % 100 < (unsigned)(drunk * 14)) out += c;
        if (!hiccup && c == ' ' && i > 6 && roll(luck) % 100 < (unsigned)(drunk * 12)) hiccup = true, out += "*hic* ";
    }
    return out;
}
}
