// Each row has four original two-bar arrangements for the existing patches.
// Each bar mask starts at bit 0, with one relative scale degree per set bit.
// Gates are percentages of a sixteenth. Transposition is in semitones.
{S::DarkPsy, 2, {
    {part(0x0091, 0x0000, "013", 155), part(0x2000, 0x0080, "52", 105)},  // Three climbing steps, two metal answers
    {part(0x0004, 0x0000, "1", 560), part(0x0800, 0x0202, "762", 90)},  // Sustained scrape, scattered replies
    {part(0x0005, 0x000a, "4341", 86), part(0x0880, 0x0900, "3120", 78)},  // Two clipped questions
    {part(0x0010, 0x0008, "a1", 385), part(0x1000, 0x4800, "530", 84)},  // Two low sweeps frame a descending high call
}},
{S::JumpUp, 2, {
    {part(0x2141, 0x0000, "0030", 190), part(0x0000, 0x1082, "750", 114)},  // Nasal repetition and an octave answer
    {part(0x48a8, 0x080a, "000b0a30", 82), part(0x0000, 0x4080, "40", 109)},  // Short low stutters and skippy finish
    {part(0x0404, 0x4042, "04750", 205), part(0x2040, 0x0400, "420", 119)},  // Rising octave shape and a low return
    {part(0x0801, 0x0804, "7420", 290), part(0x0080, 0x0100, "30", 115)},  // Downward hook with long gaps
}},
{S::LiquidDnb, 2, {
    {part(0x0244, 0x0811, "224202", 210), part(0x1000, 0x0100, "42", 210), "0453"},  // Warm pickup around a single common key
    {part(0x0840, 0x2102, "00242", 270), part(0x4002, 0x0020, "242", 160), "0334"},  // Delayed Dorian keys and spacious IV
    {part(0x0049, 0x0092, "764542", 177), part(0x2400, 0x4800, "2420", 165), "0534"},  // Two descending electric-key calls
    {part(0x0401, 0x0208, "2102", 350, 12), part(0x8080, 0x2000, "220", 166), "0254"},  // High quiet keys before slower chord settles
}},
{S::FullOn, 2, {
    {part(0x1411, 0x4201, "0474024", 195), part(0x0080, 0x0048, "242", 102), "0003"},  // Lifting seven-step answer
    {part(0x0201, 0x0401, "0464", 380), part(0x20a0, 0x40a0, "241420", 112), "0350"},  // Long wide lead on alternate downbeats
    {part(0x0124, 0x0892, "2476794", 182), part(0x5000, 0x4000, "420", 106), "0530"},  // Drop climbs in two runs then lands
    {part(0x8010, 0x0100, "740", 520), part(0x1401, 0x4050, "024420", 100), "0034"},  // Hook alternates sustained high and low notes
}},
{S::UkGarage, 2, {
    {part(0x0240, 0x0088, "0242", 193), part(0x4008, 0x1000, "204", 120), "0024"},  // Warm offbeat organ comp
    {part(0x0024, 0x4012, "20244", 153), part(0x2400, 0x0200, "420", 128), "0350"},  // Two syncopated chord pairs, high pickup
    {part(0x1010, 0x0200, "420", 290), part(0x0100, 0x4024, "2420", 105), "0540"},  // Drawn-out swung call
    {part(0x0801, 0x1001, "0420", 168), part(0x0040, 0x0120, "242", 178), "0324"},  // Strict answer across the bar line
}},
{S::Acid, 2, {
    {part(0x1008, 0x0200, "040", 120)},  // Dry keyboard punctures answer the line
    {part(0x0100, 0x0800, "27", 220)},  // One low held reply and high turnaround
    {part(0x4022, 0x8040, "00240", 86)},  // Short question with irregular repeats
    {part(0x4000, 0x2112, "04320", 133)},  // Pickup into a second-bar gated counterline
}},
{S::AcidHouse, 2, {
    {part(0x2208, 0x2020, "02420", 136), part(0x0040, 0x0101, "424", 168), "0334"},  // Rolling piano cuts and a warm response
    {part(0x4002, 0x0100, "020", 238), part(0x0080, 0x2008, "424", 110), "0540"},  // Broad jazz-organ stabs
    {part(0x00a0, 0x1014, "24202", 114), part(0x0801, 0x0100, "424", 140), "0024"},  // Two syncopated chord pairs
    {part(0x1104, 0x1104, "420420", 98), part(0x8000, 0x8000, "42", 93), "0530"},  // Three-note descending answer on repeated steps
}},
{S::AcidBreaks, 2, {
    {part(0x0022, 0x0808, "0242", 135), part(0x0800, 0x0080, "40", 106)},  // Jagged early pair, isolated backbeat answer
    {part(0x0080, 0x0090, "074", 237), part(0x8008, 0x2000, "220", 114)},  // One stretched offbeat, then a clipped pair
    {part(0x0104, 0x2104, "00032", 101), part(0x2000, 0x8010, "420", 84)},  // Two low repeated punches in each bar
    {part(0x8800, 0x4202, "46740", 145), part(0x0084, 0x0020, "022", 116)},  // Last-quarter accent and walking response
}},
{S::AcidTechno, 2, {
    {part(0x0101, 0x0808, "0010", 105)},  // Flat pedal answered by a high semitone
    {part(0x8228, 0x1000, "76420", 78)},  // Short descending metallic counterline
    {part(0x0080, 0x0040, "01", 356, -12)},  // Deep long countervoice
    {part(0x2400, 0x4049, "202024", 99)},  // Triplet-like group crosses bar boundary
}},
{S::WarehouseTechno, 2, {
    {part(0x2041, 0x2020, "00340", 122), part(0x8000, 0x0800, "20", 148)},  // Low stabs settle into a shadowed fourth
    {part(0x0424, 0x0202, "00011", 82, -12), part(0x2000, 0x4020, "020", 130)},  // Low-mid unison pulses answer in negative space
    {part(0x0100, 0x0100, "42", 378), part(0x8001, 0x4000, "004", 118)},  // Wide space around two concrete chords
    {part(0x0808, 0x8808, "42410", 111), part(0x8080, 0x0080, "020", 103)},  // Three offbeats and a late warehouse tail
}},
{S::HypnoticTechno, 2, {
    {part(0x8421, 0x4210, "0204024", 123)},  // Five-step orbit over the barline
    {part(0x0204, 0x4081, "43100", 171)},  // Seven-step pulse with slow fall
    {part(0x1209, 0x4824, "00224420", 102)},  // Uneven long-short repeats
    {part(0x0908, 0x0909, "0707292", 148)},  // Repeated night call in shifted registers
}},
{S::DetroitTechno, 2, {
    {part(0x0444, 0x2084, "024764", 180), part(0x4001, 0x0400, "020", 290), "0350"},  // Warm rising keyboard melody
    {part(0x0821, 0x8411, "7646420", 186), part(0x0100, 0x0080, "24", 190), "0543"},  // Melancholy two-phrase analog fall
    {part(0x1010, 0x1010, "4241", 255), part(0x0001, 0x0201, "042", 210), "0234"},  // Jazz upper voicing with quiet pickup
    {part(0x210a, 0x0040, "07420", 146), part(0x0020, 0x1002, "244", 180), "0034"},  // Clipped octave figure settles on long tonic
}},
{S::Hardgroove, 2, {
    {part(0x0808, 0x4044, "02042", 104)},  // Muted chord accents on the rolling swing
    {part(0x0201, 0x0080, "002", 145)},  // Low single-note comp in three spaced taps
    {part(0x0020, 0x0408, "402", 195)},  // One longer stab leaves space for toms
    {part(0x0482, 0x2082, "242264", 89)},  // Offbeat higher answer within short bursts
}},
{S::MinimalTechno, 2, {
    {part(0x0040, 0x0040, "02", 100)},  // Dry interval on the other side of the kick
    {part(0x1000, 0x0000, "4", 260, -12)},  // Single muted held pulse
    {part(0x8004, 0x0100, "420", 85)},  // Staggered three-note descent
    {part(0x0090, 0x1000, "220", 94)},  // Slightly stuttered upper pair then space
}},
{S::RollingDnb, 2, {
    {part(0x0801, 0x0808, "020a", 305), part(0x8080, 0x0100, "420", 127)},  // Long mid Reese with late murmured answer
    {part(0x2110, 0x1010, "00242", 158), part(0x0001, 0x8002, "202", 136)},  // Syncopated upward tug
    {part(0x0404, 0x4488, "004320", 145), part(0x8040, 0x0000, "24", 178)},  // Falling answer occupies the second bar
    {part(0x0040, 0x0204, "70b", 365), part(0x2001, 0x8000, "220", 104)},  // Held shadow octave, gap at first turn
}},
{S::Neurofunk, 2, {
    {part(0x0109, 0x0804, "00103", 108), part(0x4800, 0x4040, "4210", 118)},  // Tight ground-repeat and dissonant response
    {part(0x0008, 0x0010, "01", 490), part(0x8800, 0x8800, "2151", 94)},  // One long resonant sweep answered by stabs
    {part(0x4224, 0x4422, "00070010", 82), part(0x0800, 0x1080, "132", 98)},  // Deep stutters through an octave warning
    {part(0x8040, 0x1080, "7520", 210), part(0x0401, 0x0008, "141", 148)},  // Wide staggered downwards growl
}},
{S::Jungle, 3, {
    {part(0x1008, 0x0100, "020", 174), part(0x0080, 0x4008, "422", 130), "0034"},  // Chord stab interrupts the chopped break
    {part(0x0001, 0x1004, "042", 270), part(0x1000, 0x0440, "246", 116), "0350"},  // Rewound pad-style chords and a rising answer
    {part(0x8120, 0x0880, "22042", 104), part(0x0004, 0x8004, "044", 83), "0540"},  // Short dancehall spaces
    {part(0x0400, 0x0400, "40", 360, -12), part(0x0008, 0x8110, "2420", 100), "0410"},  // A low common-tone drone with sparse stab cues
}},
{S::HalftimeDnb, 2, {
    {part(0x0001, 0x0010, "02", 520), part(0x0400, 0x1000, "40", 163)},  // Two slow shadows over the backbeat
    {part(0x4040, 0x0200, "ba0", 300), part(0x0002, 0x4010, "024", 164)},  // Mid bass approaches from below
    {part(0x0100, 0x0000, "0", 690), part(0x0002, 0x2040, "420", 185)},  // One extended low phrase and a distant shot
    {part(0x0201, 0x1008, "7420", 180), part(0x4020, 0x0100, "245", 126)},  // Irregular broken downhill notes
}},
{S::ClassicTrance, 2, {
    {part(0x1255, 0x4451, "02474202464", 155), {}, "0543"},  // Silvery octave arch
    {part(0x0102, 0x2081, "46742", 205), {}, "0324"},  // Longer lead over suspended chords
    {part(0x2288, 0x1102, "0246742", 175), {}, "0423"},  // Late sequence with falling held answer
    {part(0x2449, 0x2249, "2246422474", 143), {}, "0034"},  // Rounded pulse repeats across the bar
}},
{S::ProgressiveTrance, 2, {
    {part(0x0101, 0x0202, "2454", 340), {}, "0024"},  // Slow slope from lower third to fifth
    {part(0x8040, 0x2040, "4642", 238), {}, "0430"},  // Sustained pickup over a long lower turn
    {part(0x4004, 0x2108, "44210", 260), {}, "0540"},  // Quiet fifth with two connecting notes
    {part(0x9200, 0x2044, "024742", 157), {}, "0245"},  // Shorter run spills into the next bar
}},
{S::Uplifting, 2, {
    {part(0x0841, 0x2081, "457976", 210), part(0x2008, 0x0810, "0446", 150), "0453"},  // High sixth, then leap and release
    {part(0x0402, 0x4888, "779874", 188), part(0x8040, 0x0200, "244", 173), "0534"},  // Long opening note and sequence near the crest
    {part(0x0890, 0x4444, "2474697", 151), part(0x8001, 0x2000, "042", 141), "0354"},  // Two shorter climbing trajectories
    {part(0x0201, 0x0102, "9764", 390), part(0x4080, 0x2040, "4720", 120), "0430"},  // Wide steady fall
}},
{S::Goa, 2, {
    {part(0x2429, 0x2211, "041204204", 85), part(0x1284, 0x8844, "65165756", 73)},  // Low galloping answer alternates the high acid
    {part(0x0912, 0x4889, "012102410", 88), part(0x4248, 0x2424, "67645652", 75)},  // Chromatic serpentine exchanges
    {part(0x1045, 0x8228, "07420764", 96), part(0x8510, 0x2882, "25674242", 72)},  // Octave calls and arresting half-bar returns
    {part(0x4a24, 0x9124, "2013124310", 83), part(0x1091, 0x4491, "646546752", 70)},  // Branched minor loops move against the quarter
}},
{S::Gabber, 2, {
    {part(0x0404, 0x0404, "0010", 108), part(0x4000, 0x4000, "44", 85)},  // Rough synth unison on the offbeat
    {part(0x0080, 0x0020, "61", 370), part(0x8004, 0x2000, "000", 90)},  // Held scream breaks through the pace
    {part(0x1009, 0x1009, "040041", 82), part(0x0100, 0x0100, "00", 127)},  // Two-vs-two abrupt fifth
    {part(0x2020, 0x8201, "01740", 132), part(0x0002, 0x0020, "42", 105)},  // Blocky side-to-side command
}},
{S::IndustrialHardcore, 2, {
    {part(0x0081, 0x2001, "0104", 149), part(0x1000, 0x0040, "01", 135)},  // Broken iron strikes with a low after-rattle
    {part(0x0008, 0x0008, "14", 358), part(0x1000, 0x8200, "010", 122)},  // Sparse metallic accents across a long room
    {part(0x4224, 0x2080, "000141", 83, -12), part(0x0000, 0x0404, "00", 153)},  // Low repeated chain and dissonant final hold
    {part(0x2102, 0x0840, "07217", 174), part(0x0010, 0x8001, "010", 132)},  // Alternating register clangs
}},
{S::HappyHardcore, 2, {
    {part(0x0211, 0x2041, "024764", 218), part(0x2040, 0x0200, "424", 160), "0453"},  // Bright arcing vocal-like lead
    {part(0x2110, 0x4110, "442679", 169), part(0x0001, 0x0801, "044", 188), "0340"},  // Answer moves high while keys stay grounded
    {part(0x0801, 0x8891, "7764240", 148), part(0x4020, 0x0200, "244", 149), "0534"},  // Long pickup, short cascade
    {part(0x0104, 0x0102, "4270", 333), part(0x2000, 0x2010, "442", 127), "0420"},  // One wide opening then a held home note
}},
{S::BreakbeatHardcore, 2, {
    {part(0x8108, 0x0200, "0420", 154), part(0x0040, 0x1008, "244", 87), "0004"},  // Question stabbed off the breakbeat
    {part(0x4001, 0x0100, "024", 244), part(0x0100, 0x4004, "402", 104), "0530"},  // Anthem sung in three chords
    {part(0x0092, 0x4022, "002420", 90), part(0x0800, 0x0200, "44", 120), "0034"},  // Stuttered first chord, separated upper answer
    {part(0x2400, 0x9020, "42040", 108), part(0x0021, 0x0202, "2442", 92), "0043"},  // One high stab before each downbeat
}},
{S::Idm, 2, {
    {part(0x0824, 0x0424, "023752", 128), part(0x0100, 0x4001, "424", 128), "0423"},  // Soft key fragments in an uneven loop
    {part(0x0401, 0x1008, "4260", 350), part(0x0040, 0x0101, "242", 135), "0530"},  // Long mixed-register call
    {part(0x8510, 0x2102, "7643210", 105), part(0x2002, 0x0040, "240", 152), "0003"},  // Uneven falling semitone approach
    {part(0x0082, 0x8150, "224204", 115), part(0x2010, 0x0802, "4402", 104), "0240"},  // Half-phrase chambers around a common tone
}},
{S::Braindance, 2, {
    {part(0x1108, 0x8211, "0247642", 150), {}, "0034"},  // A long bass-side pickup and an upper tumble
    {part(0x0449, 0x4849, "222444464", 100), {}, "0420"},  // Short acidic repeated notes climb slowly
    {part(0x0802, 0x0410, "7642", 298), {}, "0543"},  // Upper line leans against a long held note
    {part(0x8091, 0x9104, "07420764", 138), {}, "0350"},  // Octave recalls and a short reply
}},
{S::ClicksCuts, 2, {
    {part(0x0002, 0x0808, "002", 28)},  // One short tick with two much later taps
    {part(0x01a0, 0x0001, "4420", 22), part(0x0000, 0x2040, "24", 33)},  // Tiny clustered cut opens into a pause
    {part(0x1001, 0x0100, "070", 35), part(0x0080, 0x8004, "420", 43)},  // Opposing isolated high and low clicks
    {part(0x2000, 0x2212, "02042", 40), part(0x0410, 0x0080, "204", 27)},  // Delayed broken response
}},
{S::PolyrhythmicIdm, 2, {
    {part(0x2449, 0x2449, "0246402464", 103), part(0x0821, 0x0821, "420420", 94)},  // Five over three with a returning tonic
    {part(0x0821, 0x0821, "420640", 155), part(0x2449, 0x2449, "0246402464", 85)},  // Three and five trade the foreground
    {part(0x1084, 0x1084, "224240", 123), part(0x2449, 0x2449, "0474204742", 95)},  // Late suspended three against a five-step pulse
    {part(0x2412, 0x9048, "00242042", 95), part(0x0821, 0x0821, "420464", 125)},  // Accent groups cross the barline
}},
{S::SpaceAmbient, 2, {
    {part(0x0002, 0x0008, "40", 780), part(0x0200, 0x0200, "24", 770), "0040"},  // High common fifth and soft lower echo
    {part(0x0100, 0x0100, "04", 800, -12), part(0x0001, 0x0002, "42", 790), "0034"},  // Stacked fifths open after a long pause
    {part(0x2001, 0x0400, "247", 685), part(0x0040, 0x0010, "42", 800), "0204"},  // Light resolution shifts up the register
    {part(0x1000, 0x0000, "0", 800), part(0x0008, 0x0080, "26", 760), "0500"},  // Single sustained chord with a rising texture
}},
{S::DarkAmbient, 3, {
    {part(0x0080, 0x0200, "10", 800), part(0x0000, 0x0002, "4", 775)},  // Small semitone appears out of the drone
    {part(0x0400, 0x0000, "a", 800, -12), part(0x0002, 0x0040, "12", 760)},  // Low muted seventh approaching slowly
    {part(0x0001, 0x0020, "41", 775), part(0x0400, 0x4000, "03", 710)},  // Two wider shades frame the lower pedal
    {part(0x1000, 0x1000, "31", 755), part(0x0004, 0x0008, "24", 795)},  // Delayed falling breath declines toward tonic
}},
{S::GenerativeAmbient, 3, {
    {part(0x2004, 0x0200, "021", 330), part(0x0080, 0x4004, "432", 285)},  // Soft keys drift in thirds with offset upper answer
    {part(0x0001, 0x0802, "341", 390), part(0x1040, 0x4020, "2420", 212)},  // Long gaps close gradually
    {part(0x0020, 0x1010, "242", 439, 12), part(0x8002, 0x0100, "012", 312)},  // High key motif leaves the first bar open
    {part(0x0210, 0x2108, "02024", 240), part(0x2004, 0x4040, "4243", 275)},  // Two overlapping pendulum clocks
}},
{S::BerlinSchool, 2, {
    {part(0x5555, 0x5555, "0245420202464212", 121), {}, "0543"},  // Pulsed arpeggio marches over held strings
    {part(0x2a55, 0x2a55, "07060500706040", 145), {}, "0350"},  // Octave pedal and seventh evolve under the pad
    {part(0x2a2a, 0x2a2a, "024247024026", 116), {}, "0240"},  // Tripled short group across the barline
    {part(0x4449, 0x4449, "7642076430", 178), {}, "0430"},  // Sparse steps descend in a darker arc
}},
{S::ElectroIndustrial, 2, {
    {part(0x0881, 0x8204, "001030", 134), part(0x8010, 0x1040, "4210", 128)},  // Dry mechanical voice and hard right-hand answer
    {part(0x0010, 0x0802, "012", 310, -12), part(0x1001, 0x8040, "3140", 123)},  // Bent low statement over two long gaps
    {part(0x2052, 0x2110, "0013041", 83), part(0x0200, 0x0802, "420", 140)},  // Stuttered repeated root falls upward into answer
    {part(0x8100, 0x4088, "42101", 137), part(0x1002, 0x0400, "024", 162)},  // Late machine taps end on a semitone
}},
{S::IndustrialTechno, 2, {
    {part(0x0808, 0x1008, "1410", 114), part(0x0100, 0x0080, "01", 150)},  // Dissonance is a brief strike inside the machine
    {part(0x0040, 0x0040, "04", 276), part(0x2002, 0x4000, "120", 141)},  // Wide space surrounding a single iron loop
    {part(0x4224, 0x2224, "11201141", 74), part(0x0800, 0x8000, "00", 104)},  // Fast small clusters between heavy kicks
    {part(0x8081, 0x4100, "00141", 134, -12), part(0x1010, 0x1010, "1124", 98)},  // Low repeated tone leaves the room ringing
}},
{S::Darkwave, 2, {
    {part(0x0081, 0x2101, "24532", 290), {}, "0534"},  // Cold string-voiced contour opens in the middle
    {part(0x8208, 0x8108, "764320", 174), {}, "0340"},  // Melancholic falling hook around a common tone
    {part(0x0402, 0x1020, "0274", 352), {}, "0453"},  // Slow octave response carries the second bar
    {part(0x1021, 0x2082, "002354", 211, -12), {}, "0530"},  // Verse remains low, late upper contrast
}},
{S::Style2StepGarage, 2, {
    {part(0x0204, 0x0402, "2042", 178), part(0x4020, 0x4040, "4204", 130), "0005"},  // Muted keys on swing pockets
    {part(0x4080, 0x2010, "0420", 198), part(0x0008, 0x0102, "204", 147), "0340"},  // Late soulful chord always leaves a kick pocket
    {part(0x0809, 0x4044, "242024", 128), part(0x8080, 0x0400, "042", 131), "0540"},  // Swung pickups ask two short harmonic questions
    {part(0x1002, 0x0100, "042", 307), part(0x0040, 0x2024, "2402", 114), "0430"},  // Sparse stretched Rhodes and ghosted return
}},
{S::SpeedGarage, 2, {
    {part(0x0088, 0x0804, "0240", 113), {}, "000a"},  // Short open organ offbeats
    {part(0x1004, 0x8040, "4202", 198), {}, "040a"},  // Sustained organ signal, staggered high reply
    {part(0x2220, 0x2022, "004220", 85), {}, "0024"},  // Jabbing organ against a longer sliding bottom
    {part(0x0802, 0x0210, "4240", 128, 12), {}, "0034"},  // Octave-shifted two paired stabs
}},
{S::FutureGarage, 2, {
    {part(0x0100, 0x0410, "432", 214), part(0x0001, 0x0001, "00", 760), "0041"},  // Haunted fragments drift across a low chord
    {part(0x2000, 0x0100, "74", 368, 12), part(0x0008, 0x0008, "02", 795), "0540"},  // One distant upper call, with a dark fall
    {part(0x0808, 0x1080, "0242", 179), part(0x0001, 0x0002, "00", 800), "0320"},  // Soft clipped reply walks into a sustained pedal
    {part(0x8000, 0x4020, "320", 220, -12), part(0x0010, 0x0100, "20", 725), "0254"},  // Lower motif enters only after a long pause
}},
{S::UkBassline, 2, {
    {part(0x2010, 0x4040, "2420", 117)},  // One high organ stab in each open bass pocket
    {part(0x0080, 0x0108, "074", 156)},  // Late high cheeky answer
    {part(0x1022, 0x1024, "002420", 83)},  // Choppy upward paired stabs
    {part(0x0020, 0x0202, "420", 288, -12)},  // Stretch a lower echo into the bass pause
}},
{S::OldSkoolRave, 2, {
    {part(0x4084, 0x0820, "02042", 148), part(0x0800, 0x8004, "424", 115), "0453"},  // Classic paired buzz chords break around the drums
    {part(0x1001, 0x0080, "420", 257), part(0x0080, 0x1002, "242", 125), "0530"},  // Wide three-note chord quotation and old-school reply
    {part(0x8448, 0x2084, "0024204", 100), part(0x2001, 0x0400, "422", 110), "0034"},  // Nervous crossbar figure in short bright stabs
    {part(0x0810, 0x2010, "7420", 163), part(0x8001, 0x0100, "024", 188), "0324"},  // Downhill stab progression across a held lead
}},
{S::BleepBass, 2, {
    {part(0x0400, 0x2080, "420", 75)},  // Isolated short bleep and two low echoes
    {part(0x0040, 0x0000, "7", 180)},  // One held clear tone over two bars
    {part(0x0084, 0x0400, "221", 82)},  // A high repeated pair with a delayed ending
    {part(0x2000, 0x4044, "4240", 65)},  // Small late cluster stays high above the bass
}},
{S::RaveRevival, 2, {
    {part(0x1041, 0x0810, "02464", 195), part(0x0010, 0x4101, "4772", 145), "0320"},  // Open rising chord hook and a clean sung answer
    {part(0x0204, 0x0404, "7642", 245), part(0x2020, 0x8040, "4420", 143), "0543"},  // Descends through a massive second half
    {part(0x0488, 0x2042, "002474", 110), part(0x2000, 0x0200, "42", 288), "0354"},  // Short repeated chord jolts before a stretched answer
    {part(0x2002, 0x2020, "0424", 265), part(0x0100, 0x0202, "467", 115), "0430"},  // One broad chord in each half then a double turn
}},
{S::RaveTechno, 2, {
    {part(0x2109, 0x1084, "0010410", 106), part(0x8020, 0x8200, "4240", 97)},  // Short pressing stabs and an isolated vocal answer
    {part(0x0844, 0x4422, "1410410", 107), part(0x8201, 0x1100, "02402", 91)},  // Antiphonal four-bar feel on unequal hits
    {part(0x2002, 0x2120, "04110", 165), part(0x0100, 0x0802, "424", 92)},  // One held stab then a stuttered return
    {part(0x4420, 0x8414, "4104101", 92), part(0x0082, 0x2081, "02420", 110)},  // Acidic interval unevenly cuts quarter-note grid
}},
