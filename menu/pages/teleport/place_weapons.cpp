#include "teleport/place_weapons.hpp"

using namespace ol;

namespace {

/* What lies at each place of the two lists, sorted by the id of the place. The names say most of them. The game's own data says
 * all the others among the unique ones: the item that makes the look only fits into this weapon. */
// clang-format off
constexpr PlaceWeapon weapons[] = {
    {3136, true, Weapon::ScorpioNipper38}, /* Assassin Nipper .38 */
    {3137, true, Weapon::ScorpioNipper38}, /* Turnt Nipper .38 */
    {3138, true, Weapon::KloseK17MCD}, /* Stoner K17 MCD */
    {3139, true, Weapon::Duke1922}, /* Deadringer 1922 */
    {3140, true, Weapon::Duke1922}, /* Money Bag 1922 */
    {3141, true, Weapon::Duke1922}, /* Martha's 1922 */
    {3142, true, Weapon::FairviewKalinga50}, /* Black Eagle Import Kalinga */
    {3143, true, Weapon::HillingerM306TMR}, /* Black Eagle Import M306 TMR */
    {3144, true, Weapon::HawkAndLittle38}, /* Cargo H&L .38 */
    {3145, true, Weapon::GoodwinLMG6}, /* Mercenary LMG 6 */
    {3146, true, Weapon::HawkAndLittle38}, /* Lyle's H&L .38 */
    {3147, true, Weapon::ShrewsburyDrifter}, /* Dirty Drifter */
    {3148, true, Weapon::DukeMustang357}, /* Couch Potato Mustang .357 */
    {3149, true, Weapon::ScorpioAkulus}, /* Swamp Bait Akulus */
    {3150, true, Weapon::WorthamW10}, /* Little Friend W-10 */
    {3151, true, Weapon::ZhangWuType9}, /* Conspiracist Type 9 */
    {3152, true, Weapon::BZIVatra}, /* Double Cross Vatra */
    {3153, true, Weapon::VomFeuerVF5}, /* Crabshack VF5 */
    {3154, true, Weapon::ShrewsburySM69}, /* Cruel Huntsman's SM-69 */
    {3155, true, Weapon::FortuneAndSonGorse425}, /* Smuggler Gorse 425 */
    {3156, true, Weapon::GoodwinComshot12}, /* Unpacked Comshot 12 */
    {3157, true, Weapon::Duke556}, /* Cockroach Xtreme 556 */
    {3158, false, Weapon::DeeverTechGLR40}, /* Deever Tech GLR40 */
    {3159, true, Weapon::Duke556}, /* Cold War 556 */
    {3160, true, Weapon::KozlovKZ59}, /* Drug Mule KZ-59 */
    {3161, true, Weapon::WorthamW22}, /* Redneck W-22 */
    {3162, true, Weapon::FortuneAndSonLaird350}, /* Twin's Laird 350 */
    {3163, true, Weapon::ShrewsburySMS01}, /* IAA SMS-01 */
    {3164, true, Weapon::FairviewFFSR}, /* Internal Affairs FF-SR */
    {3165, true, Weapon::ShrewsburySM69}, /* FIB SM-69 */
    {3167, true, Weapon::DivingKnife}, /* Explorer's Knife */
    {3168, true, Weapon::BushcraftKnife}, /* Tallaloko Knife */
    {3169, true, Weapon::CombatKnife}, /* Soldier's Combat Knife */
    {3193, true, Weapon::SchlammDRX}, /* The Patriarch DRX */
    {5118, true, Weapon::ShrewsburyHobo}, /* Backdoor Hobo */
    {5119, true, Weapon::FortuneAndSonGorse425}, /* Basher Gorse 425 */
    {5120, true, Weapon::Duke1922}, /* Brainwasher 1922 */
    {5121, true, Weapon::GirardiSuper400}, /* Bruiser Super400 */
    {5122, true, Weapon::FortuneAndSonMoreland850}, /* CPD Moreland 850 */
    {5123, true, Weapon::BaseballBat}, /* Candy Suxxx Bat */
    {5124, true, Weapon::WorthamW10}, /* Chromium W-10 */
    {5125, true, Weapon::BZIVatra}, /* Chronic Vatra */
    {5126, true, Weapon::Duke556}, /* Clunker 556 */
    {5127, true, Weapon::FairviewKalinga50}, /* Convict Kalinga .50 */
    {5128, true, Weapon::WorthamW14}, /* Copperheads W-14 */
    {5129, true, Weapon::BushcraftKnife}, /* Cursed Knife */
    {5130, true, Weapon::ShrewsburyDrifter}, /* Darknite Drifter */
    {5131, true, Weapon::SchlammDW9}, /* Dazzler DW-9 */
    {5132, true, Weapon::DeeverTechDSG}, /* Eris Fresh DSG */
    {5133, true, Weapon::KozlovKVGA12}, /* Final Chapter KVGA-12 */
    {5134, true, Weapon::MasonAndKeenShortstraw}, /* Final Chapter Shortstraw */
    {5135, true, Weapon::FortuneAndSonLaird350}, /* Fincredible Laird 350 */
    {5136, true, Weapon::ShrewsburySM69}, /* Firebreak SM-69 */
    {5137, true, Weapon::Duke556}, /* GRX 556 */
    {5138, true, Weapon::AdBFRA}, /* Guardia Brothers FRA */
    {5139, true, Weapon::VomFeuerVF5}, /* Guardia Brothers VF5 */
    {5140, true, Weapon::ShrewsburySMS01}, /* Gun Nut SMS-01 #1 */
    {5141, true, Weapon::ShrewsburySMS01}, /* Gun Nut SMS-01 #2 */
    {5142, true, Weapon::FortuneAndSonMoreland850}, /* Gutterball Moreland 850 */
    {5143, true, Weapon::GoodwinComshot12}, /* Hellspawn Comshot 12 */
    {5144, true, Weapon::DukeMustang357}, /* Honky Tonk Mustang .357 */
    {5145, true, Weapon::GirardiSuper400}, /* Hostile Super400 */
    {5146, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #1 */
    {5147, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #2 */
    {5149, true, Weapon::FairviewFF50}, /* Island Poacher FF-50 */
    {5150, true, Weapon::HawkAndLittle38}, /* Jack Sheepe H&L .38 */
    {5151, true, Weapon::ScorpioAkulus}, /* Kingfishers Akulus */
    {5152, true, Weapon::FortuneAndSonLaird350}, /* Kingfishers Laird 350 */
    {5153, true, Weapon::WorthamW22}, /* Kingfishers W-22 */
    {5154, true, Weapon::HillingerHeathen}, /* Kingpin Heathen */
    {5155, true, Weapon::Duke556}, /* Kolt & Associates 556 */
    {5156, true, Weapon::BZIVatra}, /* Kolt & Associates Vatra */
    {5157, true, Weapon::KozlovKZ59}, /* La Polilla Negra KZ-59 */
    {5158, true, Weapon::VomFeuerVFG1}, /* La Polilla Negra VF-G1 */
    {5159, true, Weapon::KozlovHind}, /* Little Cuba Hind */
    {5160, true, Weapon::ScorpioNipper38}, /* Mahi Nipper .38 */
    {5161, true, Weapon::ShrewsburyHobo}, /* Marabunta Grande Hobo */
    {5162, true, Weapon::KozlovKZ59}, /* Marabunta Grande KZ-59 */
    {5163, true, Weapon::ZhangWuType9}, /* Marabunta Grande Type 9 */
    {5164, true, Weapon::VomFeuerVF5}, /* Midlife Crisis VF5 */
    {5165, true, Weapon::FortuneAndSonLaird350}, /* Mister Mangrove Laird 350 */
    {5166, true, Weapon::WorthamW10}, /* Moneymaker W-10 */
    {5167, true, Weapon::HawkAndLittleMediator}, /* Mossy Mediator */
    {5168, true, Weapon::ZhangWuType9}, /* Neon Sunset Type 9 */
    {5169, true, Weapon::KozlovKZ59}, /* Nightmare KZ-59 */
    {5170, true, Weapon::KloseK17}, /* Nite Raptor K17 */
    {5171, true, Weapon::GirardiAZ1200}, /* Nitepower AZ1200 */
    {5172, true, Weapon::KloseK17}, /* PTT Youngin$ K17 */
    {5173, true, Weapon::KozlovKZ59}, /* Pete's KZ-59 */
    {5175, true, Weapon::GirardiES9}, /* Quarter Mile ES9 */
    {5176, true, Weapon::HawkAndLittle38}, /* Ride Free H&L .38 */
    {5177, true, Weapon::SchlammDRX}, /* Rogue Alpha DRX */
    {5178, true, Weapon::FortuneAndSonGorse425}, /* San4San Gorse 425 */
    {5179, true, Weapon::KloseK17}, /* San4San K17 */
    {5180, true, Weapon::KozlovKZ59}, /* San4San KZ-59 */
    {5181, true, Weapon::GirardiES9}, /* Sand Storm ES9 */
    {5182, true, Weapon::VomFeuerVF5C}, /* Scrapper VF5C */
    {5183, true, Weapon::WorthamW14}, /* Shack Attack W-14 */
    {5184, true, Weapon::DivingKnife}, /* Shark Knife */
    {5185, true, Weapon::BZIVatra}, /* Spangled Vatra */
    {5186, true, Weapon::Duke556}, /* Star Spangled 556 */
    {5187, true, Weapon::GirardiES18}, /* The Guardian ES18 */
    {5188, true, Weapon::Duke1922}, /* The Silver 1922 */
    {5189, true, Weapon::GirardiVerro}, /* Throttler Verro */
    {5190, true, Weapon::HillingerHeathen}, /* Vice City Heathen */
    {5191, true, Weapon::FortuneAndSonMoreland850}, /* Watcher Pro Moreland 850 */
    {5192, true, Weapon::MasonAndKeenLongshot}, /* Woodhatch Longshot */
    {5193, true, Weapon::ScorpioNipper38}, /* Zodiac Nipper .38 */
    {6845, false, Weapon::FairviewKalinga50}, /* .50 Pistol */
    {6846, false, Weapon::Duke556}, /* 556 Shortcut */
    {6847, false, Weapon::AdBM350}, /* ADB M350 */
    {6848, false, Weapon::AdBM350}, /* ADB M350 Longarm */
    {6850, false, Weapon::BaseballBat}, /* Baseball bat #1 */
    {6851, false, Weapon::BaseballBat}, /* Baseball bat #2 */
    {6852, false, Weapon::BaseballBat}, /* Baseball bat #3 */
    {6853, false, Weapon::BaseballBat}, /* Baseball bat (Los Santos Corkers) */
    {6854, false, Weapon::DeeverTechDSG}, /* Deever Tech DSG, Girardi Super400, Laird 350 */
    {6855, false, Weapon::DeeverTechGLR40}, /* Deever Tech GLR40 */
    {6856, false, Weapon::Duke556}, /* Duke 556 Assault Rifle */
    {6857, false, Weapon::DukeMustang357}, /* Duke Mustang .357 */
    {6858, false, Weapon::GirardiES9}, /* ES9 */
    {6859, false, Weapon::FairviewFFSR}, /* FF-SR Sniper Rifle */
    {6860, false, Weapon::FortuneAndSonLaird350}, /* Fortune & Son Laird 350 #1 */
    {6861, false, Weapon::FortuneAndSonLaird350}, /* Fortune & Son Laird 350 #2 */
    {6862, false, Weapon::GolfIron}, /* Golf clubs #1 */
    {6863, false, Weapon::GolfIron}, /* Golf clubs #2 */
    {6864, false, Weapon::DeeverTechGLR40}, /* Grenade launcher */
    {6866, false, Weapon::HawkAndLittle38}, /* H&L .38 Revolver */
    {6867, false, Weapon::StickyBomb}, /* Sticky bombs #1 */
    {6868, false, Weapon::StickyBomb}, /* Sticky bombs #2 */
    {6869, false, Weapon::StickyBomb}, /* Sticky bombs #3 */
    {6870, false, Weapon::StickyBomb}, /* Sticky bombs #4 */
    {6871, false, Weapon::StickyBomb}, /* Sticky bombs #5 */
    {6872, false, Weapon::StickyBomb}, /* Sticky bombs #6 */
    {6873, false, Weapon::StickyBomb}, /* Sticky bombs #7 */
    {6874, false, Weapon::StickyBomb}, /* Sticky bombs #8 */
    {6875, false, Weapon::StickyBomb}, /* Sticky bombs #9 */
    {6876, false, Weapon::ClawHammer}, /* Hammer */
    {6877, false, Weapon::HaunersHAT}, /* Hauners H-AT */
    {6878, false, Weapon::HillingerBoomer}, /* Hillinger Boomer */
    {6879, false, Weapon::HillingerM306TMR}, /* Hillinger M306 TMR */
    {6880, false, Weapon::ShrewsburyHobo}, /* Hobo Shotgun #1 */
    {6881, false, Weapon::ShrewsburyHobo}, /* Hobo Shotgun #2 */
    {6882, false, Weapon::WorthamW22}, /* Small hunting rifle */
    {6883, false, Weapon::KozlovKZ59}, /* Kozlov KZ-59 Assault Rifle */
    {6884, false, Weapon::GoodwinLMG6}, /* LMG 6 */
    {6885, false, Weapon::FortuneAndSonLaird350}, /* Laird 350 Sniper Rifle #1 */
    {6886, false, Weapon::FortuneAndSonLaird350}, /* Laird 350 Sniper Rifle #2 */
    {6887, false, Weapon::FortuneAndSonLaird350}, /* Laird 350 Sniper Rifle #3 */
    {6890, false, Weapon::ArrasFlasher}, /* Flare gun #1 */
    {6891, false, Weapon::ArrasFlasher}, /* Flare gun #2 */
    {6892, false, Weapon::Machete}, /* Machete #1 */
    {6893, false, Weapon::Machete}, /* Machete #2 */
    {6894, false, Weapon::Molotov}, /* Molotov cocktails #1 */
    {6895, false, Weapon::Molotov}, /* Molotov cocktails #2 */
    {6896, false, Weapon::Molotov}, /* Molotov cocktails #3 */
    {6897, false, Weapon::Molotov}, /* Molotov cocktails #4 */
    {6898, false, Weapon::Molotov}, /* Molotov cocktails #5 */
    {6899, false, Weapon::Molotov}, /* Molotov cocktails #6 */
    {6900, false, Weapon::Molotov}, /* Molotov cocktails #7 */
    {6901, false, Weapon::Molotov}, /* Molotov cocktails and hammer */
    {6902, false, Weapon::ScorpioNipper38}, /* Nipper .38 Pistol */
    {6903, false, Weapon::HaunersHAT}, /* Rocket launcher #1 */
    {6904, false, Weapon::HaunersHAT}, /* Rocket launcher #2 */
    {6905, false, Weapon::HaunersHAT}, /* Rocket launcher #3 */
    {6906, false, Weapon::HaunersHAT}, /* Rocket launcher #4 */
    {6907, false, Weapon::HaunersHAT}, /* Hauners H-AT rocket launcher #1 */
    {6908, false, Weapon::HaunersHAT}, /* Hauners H-AT rocket launcher #2 */
    {6909, false, Weapon::Wrench}, /* Ratchet wrench */
    {6910, false, Weapon::ShrewsburySM69}, /* SM-69 Sniper Rifle */
    {6911, true, Weapon::KozlovKZ59}, /* San4San KZ-59 Assault Rifle */
    {6915, false, Weapon::Cleaver}, /* Sniper rifle and cleaver */
    {6916, false, Weapon::Shovel}, /* Shovels */
    {6917, false, Weapon::Wrench}, /* Wrench #1 */
    {6918, false, Weapon::Wrench}, /* Wrench #2 */
    {6919, false, Weapon::Wrench}, /* Wrench #3 */
    {6920, false, Weapon::ScorpioNipper38}, /* Scorpio Nipper .38 */
    {6921, false, Weapon::ShrewsburySM69}, /* Shrewsbury SM-69 */
    {6922, false, Weapon::ShrewsburySM69}, /* Shrewsbury SM-69 Longarm */
    {6923, false, Weapon::ShrewsburySM69}, /* Shrewsbury SM69 Sniper Rifle */
    {6924, false, Weapon::FragGrenade}, /* Frag grenades #1 */
    {6925, false, Weapon::FragGrenade}, /* Frag grenades #2 */
    {6926, false, Weapon::WorthamW10}, /* W-10 SMG */
    {6927, false, Weapon::WorthamW22}, /* W-22 Small Game Rifle */
    {6928, false, Weapon::WorthamW22}, /* W-22 Small Hunting Rifle */
    {6929, false, Weapon::WorthamWCR1}, /* Wortham WCR-1 */
    {6930, false, Weapon::FortuneAndSonLaird350}, /* Two Laird 350 */
    {7404, true, Weapon::ShrewsburySM69}, /* Killtelligence SM-69 #1 */
    {7405, true, Weapon::KloseK17}, /* EJ's K17 #1 */
    {7406, true, Weapon::ScorpioNipper38}, /* Low Point Nipper .38 #1 */
    {7875, false, Weapon::AluminumBat}, /* Aluminum Bat */
    {7876, false, Weapon::BaseballBat}, /* Smasher Baseball Bat */
    {7877, false, Weapon::BaseballBat}, /* Baseball Bat */
    {7878, false, Weapon::ScorpioNipper38}, /* Nipper .38 Pistol #2 */
    {7879, false, Weapon::BZIVatra}, /* Vatra SMG */
    {7880, false, Weapon::FortuneAndSonGorse425}, /* Gorse Shotgun */
    {7881, false, Weapon::Wrench}, /* Wrench */
    {7882, false, Weapon::Wrench}, /* Wrench #2 #2 */
    {7883, false, Weapon::Wrench}, /* Wrench #3 #2 */
    {7884, false, Weapon::BaseballBat}, /* Baseball Bat #2 */
    {7885, false, Weapon::PoolCue}, /* Pool Cue */
    {7886, false, Weapon::Spade}, /* Spade */
    {7887, false, Weapon::HawkAndLittleMediator}, /* Hawk & Little Mediator */
    {7888, false, Weapon::DukeMustang357}, /* Duke Mustang .357 Revolver */
    {7889, false, Weapon::GolfIron}, /* Golf Clubs & Shovel */
    {7890, false, Weapon::GolfIron}, /* Golf Club */
    {7891, false, Weapon::ClawHammer}, /* Hammer #2 */
    {7962, true, Weapon::BushcraftKnife}, /* Ghost Ship Knife */
    {8002, true, Weapon::DeeverTechDSG}, /* Pocketblast DSG */
    {8003, true, Weapon::KloseK17MCD}, /* Dumpster K17 MCD */
    {8004, true, Weapon::KloseK17}, /* DWNPLY's K17 */
    {8005, true, Weapon::BushcraftKnife}, /* Donnie's Knife */
    {8006, true, Weapon::HawkAndLittle38}, /* Donnie's H&L .38 */
    {8975, false, Weapon::Molotov}, /* Molotov cocktails #8 */
    {8976, false, Weapon::Molotov}, /* Molotov cocktails #9 */
    {8977, false, Weapon::Spade}, /* Spade #2 */
    {8978, false, Weapon::Spade}, /* Spade #2 #2 */
    {8979, false, Weapon::WorthamW22}, /* W-22 Small Game Rifle #2 */
    {8980, false, Weapon::WorthamWCR1}, /* WCR-1 Compact Revolver */
    {8981, false, Weapon::Spade}, /* Spade #3 */
    {8982, false, Weapon::GasCan}, /* Jerry can */
    {8983, false, Weapon::PipeWrench}, /* Pipe wrench */
    {8984, false, Weapon::WorthamWCR1}, /* WCR-1 Compact Revolver #2 */
    {8985, false, Weapon::ClubHammer}, /* Club hammer */
    {8986, false, Weapon::GasCan}, /* Jerry can #2 */
    {8987, false, Weapon::FairviewFFSR}, /* Fairview FF-SR Sniper Rifle */
    {8988, false, Weapon::BaseballBat}, /* Baseball bat #4 */
    {8989, false, Weapon::Duke556}, /* 556 Assault Rifle */
    {8990, false, Weapon::FortuneAndSonLaird350}, /* Laird 350 Sniper Rifle #4 */
    {8991, false, Weapon::StickyBomb}, /* Sticky bombs #10 */
    {8992, false, Weapon::FortuneAndSonLaird350}, /* Laird 350 Sniper Rifle #5 */
    {8993, false, Weapon::HaunersHAT}, /* Hauners H-AT Rocket Launcher */
    {8994, false, Weapon::HaunersHAT}, /* Rocket launcher #5 */
    {8995, false, Weapon::FortuneAndSonLaird350}, /* Fortune & Son Laird 350 #3 */
    {8996, false, Weapon::FortuneAndSonMoreland850}, /* Fortune & Son Moreland 850 */
    {8997, false, Weapon::BZIVatra}, /* BZI Vatra */
    {8998, false, Weapon::FortuneAndSonGorse425}, /* Fortune & Son Gorse 425 */
    {8999, false, Weapon::PoolCue}, /* Pool cue */
    {9000, false, Weapon::BaseballBat}, /* Baseball bat #5 */
    {9001, false, Weapon::BaseballBat}, /* Baseball bat #6 */
    {9002, false, Weapon::WorthamW22}, /* Wortham W-22 */
    {9003, false, Weapon::Machete}, /* Machete #3 */
    {9004, false, Weapon::PipeWrench}, /* Pipe wrench #2 */
    {9005, false, Weapon::Shovel}, /* Shovel */
    {9006, false, Weapon::BaseballBat}, /* Baseball bat #7 */
    {9007, false, Weapon::ShrewsburyHobo}, /* Shrewsbury Hobo */
    {9008, false, Weapon::GirardiES9}, /* Girardi ES9 */
    {9009, false, Weapon::PipeWrench}, /* Pipe wrench #3 */
    {9010, false, Weapon::GolfIron}, /* Golf club #3 */
    {9011, false, Weapon::BaseballBat}, /* Baseball bat #8 */
    {9012, false, Weapon::Spade}, /* Spade #4 */
    {9013, false, Weapon::BaseballBat}, /* Baseball bat #9 */
    {9014, false, Weapon::Molotov}, /* Molotov cocktails #10 */
    {9015, false, Weapon::VegetableKnife}, /* Vegetable knife */
    {9016, false, Weapon::Pipe}, /* Pipe */
    {9017, false, Weapon::Cleaver}, /* Cleaver */
    {9018, false, Weapon::Cleaver}, /* Cleaver #2 */
    {9019, false, Weapon::FortuneAndSonLaird350}, /* Fortune & Son Laird 350 #4 */
    {9020, false, Weapon::KozlovKZ59}, /* Kozlov KZ-59 */
    {9021, false, Weapon::HaunersHAT}, /* Hauners H-AT #2 */
    {9022, false, Weapon::WorthamW14}, /* Wortham W-14 */
    {9023, false, Weapon::FortuneAndSonGorse425}, /* Gorse 425 */
    {9024, false, Weapon::KozlovKZ59}, /* Kozlov KZ-59 #2 */
    {9025, false, Weapon::ClawHammer}, /* Hammer #3 */
    {9026, false, Weapon::Molotov}, /* Molotov cocktails #11 */
    {9027, false, Weapon::StickyBomb}, /* Sticky bombs #11 */
    {9028, false, Weapon::GasCan}, /* Jerry can #3 */
    {9030, false, Weapon::ShrewsburySM69}, /* SM-69 Sniper Rifle #2 */
    {9031, false, Weapon::PipeWrench}, /* Pipe wrench #4 */
    {9032, false, Weapon::Wrench}, /* Wrench #4 */
    {9469, true, Weapon::FairviewKalinga50}, /* Gil's Kalinga .50 */
    {9470, true, Weapon::FairviewKalinga50}, /* Black Eagle Import Kalinga .50 */
    {9471, true, Weapon::Duke1922}, /* Raul's 1922 */
    {9472, true, Weapon::Duke1922}, /* Russo's 1922 */
    {9473, true, Weapon::Duke1922}, /* Brian's 1922 */
    {9474, true, Weapon::Duke1922}, /* Monty's 1922 */
    {9475, true, Weapon::WorthamWCR1}, /* Iron & Oak WCR1 */
    {9476, true, Weapon::SchlammDW9}, /* Furry DW-9 */
    {9477, true, Weapon::SchlammDW9}, /* Furry DW-9 #2 */
    {9478, true, Weapon::SchlammDW9}, /* Furry DW-9 #3 */
    {9479, true, Weapon::SchlammDW9}, /* Furry DW-9 #4 */
    {9480, true, Weapon::WorthamW10}, /* Roxy's W-10 */
    {9481, true, Weapon::WorthamW10}, /* Bae-Luxe's W-10 */
    {9482, true, Weapon::WorthamW10}, /* Tyrone's W-10 */
    {9483, true, Weapon::Duke556}, /* Raul's CQB 556 */
    {9484, true, Weapon::Duke556}, /* Raul's Heist 556 */
    {9485, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 */
    {9486, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #3 */
    {9487, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #4 */
    {9488, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #5 */
    {9489, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #6 */
    {9490, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #7 */
    {9491, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #8 */
    {9492, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #9 */
    {9493, true, Weapon::FortuneAndSonLaird350}, /* Hunter's Laird 350 #10 */
    {9494, true, Weapon::AluminumBat}, /* Buntosaurus Bat */
    {9495, true, Weapon::AluminumBat}, /* Bae-Luxe's Bat */
};
// clang-format on

consteval bool isSorted() {
    for (int32_t i = 1; i < count(weapons); i++) {
        if (weapons[i - 1].place >= weapons[i].place) {
            return false;
        }
    }
    return true;
}
static_assert(isSorted(), "weaponAt looks for them in the order of their ids");

} // namespace

const List<const PlaceWeapon> placeWeapons = weapons;

const PlaceWeapon *weaponAt(const CatalogEntry &entry) {
    int32_t first = 0;
    int32_t end = count(weapons);
    while (first < end) {
        const int32_t middle = first + ((end - first) / 2);
        if (weapons[middle].place == entry.id) {
            return &weapons[middle];
        }
        if (weapons[middle].place < entry.id) {
            first = middle + 1;
        } else {
            end = middle;
        }
    }
    return nullptr;
}
