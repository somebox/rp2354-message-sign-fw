#pragma once
// The demo playlist. The long messages are PixelTheater/retrotext's (src/messages.cpp at 56046f3), shown as
// it showed them: smooth scroll, ALL-CAPS words bright. The rest show off marquee's transitions and animations.

namespace demo {

constexpr const char* kItems[] = {
    "{tr:flip}{align:center}RP2354{page}{tr:type}{align:left}message sign",
    "{mode:scroll}{emph:caps}Did you know? The speed of light is approximately 299,792 kilometers per second. The "
    "Earth revolves around the Sun at a speed of about 30 kilometers per second. A single teaspoon of honey "
    "represents the life work of 12 bees. The human brain contains approximately 86 billion neurons.",
    "{tr:slide-up}{align:center}{b}Fonts{/b}{page}{font:modern}Modern 4x6{page}{font:retro}Retro 4x6{page}"
    "Classic 5x7",
    "{anim:meteor:8s}",
    "{mode:scroll}{emph:caps}Fascinating facts: Water expands by about 9% when it freezes. The Eiffel Tower can be "
    "15 cm taller during the summer due to thermal expansion. Bananas are berries, but strawberries aren't. "
    "Octopuses have three hearts and blue blood. A day on Venus is longer than a year on Venus.",
    "{tr:dissolve}{align:center}{fx:pulse}glow{/fx}{page}{tr:wipe}{fx:sparkle}sparkle{/fx}{page}{tr:fade}"
    "{fx:blink}blink{/fx}{page}{tr:slide-left}{inv} invert {/inv}",
    "{mode:scroll}{emph:caps}Science wonders: There are more stars in the universe than grains of sand on all the "
    "Earth's beaches. The human body contains enough iron to make a 3-inch nail. Honey never spoils - "
    "archaeologists have found pots of honey in ancient Egyptian tombs that are over 3,000 years old and still "
    "edible.",
    "{anim:space:12s}",
    "{mode:scroll}{emph:caps}Amazing nature: A group of flamingos is called a flamboyance. Butterflies taste with "
    "their feet. A day on Mars is only 37 minutes longer than a day on Earth. The shortest war in history was "
    "between Britain and Zanzibar in 1896 - it lasted only 38 minutes.",
    "{tr:type}{icon:note} {b}NOW{/b} playing{pause:1s}{page}{tr:flip}{scroll:fit}{speed:5}Symbols: {icon:heart} "
    "{icon:star} {icon:sun} {icon:smile} 21{icon:degree}C caf\xC3\xA9 na\xC3\xAFve",
    "{mode:scroll}{emph:caps}Space facts: The Sun makes up 99.86% of the mass of our solar system. If you could "
    "fold a piece of paper 42 times, it would reach the Moon. The Great Wall of China is not visible from space "
    "with the naked eye, contrary to popular belief. The first photograph of a black hole was taken in 2019.",
    "{mode:step}{speed:4}{emph:caps}Human body marvels: Your heart beats about 100,000 times every day. Your brain "
    "uses 20% of your body's total energy.",
    "{mode:scroll}{emph:caps}Technology insights: The first computer mouse was made of wood in 1964. The average "
    "smartphone today has more computing power than NASA had for the entire Apollo 11 mission. The first webcam "
    "was invented to monitor a coffee pot at Cambridge University.",
    "{mode:scroll}{emph:caps}Historical curiosities: Cleopatra lived closer in time to the Moon landing than to the "
    "building of the Great Pyramid. The ancient Egyptians used honey as an antibiotic. The first oranges weren't "
    "orange - they were green.",
};

}  // namespace demo
