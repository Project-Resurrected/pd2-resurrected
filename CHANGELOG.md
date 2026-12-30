# Changelog

Player-facing changes, newest first. Entries follow PD2 unless noted. Until multiplayer, a build may break characters (ADR 0003).

### 0.11.0-alpha (2026-12-29)

- TCP/IP: a stack's Cube leftovers only go back to the player who transmuted it (#2129, thanks @x49QK2S25Jv)
- Verified TCP/IP guests now see the chat replies of /aura, /portal, /noexp and /set-home (#3433, thanks @x49QK2S25Jv)
- A guest's /noexp or /set-home is no longer lost when another request follows it (#3433, thanks @x49QK2S25Jv)
- Colour codes in other players' chat messages no longer change how the line looks (#3567, thanks @x49QK2S25Jv)
- The Archangel's Wake tooltip no longer says you own the look when you don't.
- The Phlegethon's lava now flows and glows like the lava of D2R's own maps.
- Maps can now use D2R’s moving liquids without rebuilding the map images (#3646).
- Added flowing lava to all four Demon Road layouts in HD. (#3647)
- Green water now flows around the banks and bridges in all three Poisoned Well layouts.
- Rivers and pools now ripple around the banks and bridges of the Torajan Jungle.
- Added flowing lava to Stygian Caverns and the Stronghold of Acheron (#3651).
- Animated the River of Blood and the moat at the Temple of the Triune (#3652).
- Added moving water to all three layouts of the Sewers of Harrogath (#3653).
- Water now ripples around Kurast, the Fallen Gardens and Rathma's waterways.
- Added ripples to the canals and ponds in Caldeum, Marketplace, Cistern, Aranoch and the Djinn maps.
- Added moving water to the rocky channels of Blood Moon and the Skovos Stronghold.
- Added moving water to the rivers in Descent, Daken-Shar and Hidden Waterways.
- Added moving water beside the ice shelves in Ancestral Trial, Kanemith and Colonnades of Madness.
- Added shared tools for fitting moving water around shorelines and bridges.
- Added support for moving Ice Cave water in the map builder (#3670).

#### Maps

- Fixed a build failure on maps with densely detailed water edges (#3671).
- Shoreline fitting now distinguishes stacked variants of the same floor tile.
- Shoreline tools can now fit water more precisely through small openings in layered floors.
- Map authors can adjust shallow water colour, opacity and ripple strength per layout.
- Fixed tiny gaps along diagonal water edges at detailed shoreline cutouts.
- Water surfaces can now share edge vertices so waves stay joined as they move.
- Empty shoreline batches no longer prevent water from building in the Colonnades.
- Hitting a monster with Rabies no longer stops the game. (#3688, thanks @RuffDood)
- Right-clicking a second map no longer changes the event odds of the map you have open (#3691, thanks @x49QK2S25Jv)
- Immortal King's Soul Cage and the Palace Cellar Level 1 entrance show their names (#3698, thanks @x49QK2S25Jv)
- An Amazon avoiding a ranged attack no longer raises a game error (#3701, thanks @x49QK2S25Jv)
- A Council Member's Hydra shows its end effect and no longer raises a game error (#3702, thanks @x49QK2S25Jv)
- Many PD2 boss missiles that were invisible in HD now show, such as Rathma's, Iskatu's and Urzael's (#3705, thanks @x49QK2S25Jv)
- Fire Golems and some aura-enchanted bosses no longer raise a game error on each aura hit (#3707, thanks @x49QK2S25Jv)
- Badly wounded spiders no longer raise game errors as they run (#3708, thanks @x49QK2S25Jv)
- Low-level grimoires no longer roll a bonus to a hidden skill, which raised a game error (#3709, thanks @x49QK2S25Jv)
- Bind Demon works on 11 more PD2 demons, such as the Flayers, Soul Killers and Hell Spawn in maps (#3710, thanks @x49QK2S25Jv)
- Summon Goatman's bonus now reaches Summon Tainted's fireball, as its tooltip says (#3715, thanks @x49QK2S25Jv)
- Warlock tooltips show the missing demon synergies, casting delays and Blade Warp's radius (#3715, thanks @x49QK2S25Jv)
- Warlock skill charges on magic and rare items are as common as the other classes' (#3716, thanks @x49QK2S25Jv)
- Throwing knives no longer roll bonuses to Warlock skills (#3716, thanks @x49QK2S25Jv)
- Anya can put your name on quivers, as in Project Diablo 2 (#3717, thanks @x49QK2S25Jv)
- TCP/IP guests now see the Area Level line above Monsters Remaining (#3718, thanks @x49QK2S25Jv)
- Season Challenges: a TCP/IP guest who rejoins the same game gets kill credit again (#3723, thanks @x49QK2S25Jv)
- TCP/IP guests need Rite of Passage for every map's red portal, not only for some maps (#3726, thanks @x49QK2S25Jv)
- TCP/IP hosts forget guests who left, so later guests keep the altar, Ctrl+click splits and tab routing (#3728, thanks @x49QK2S25Jv)
- Three rare maps or dungeons make a new one again, and rare T1 maps no longer become a normal map (#3730, thanks @x49QK2S25Jv)
- Angelic and Arcane Orbs work on normal maps, as their tooltips say (#3730, thanks @x49QK2S25Jv)
- Open wounds from monsters deal mercenaries and summons a quarter, as intended, not the full damage (#3731, thanks @x49QK2S25Jv)
- Magic and rare quivers and throwing weapons can be crafted, rerolled and corrupted in the Cube (#3732, thanks @x49QK2S25Jv)
- One normal quiver no longer makes a second one in the Cube (#3732, thanks @x49QK2S25Jv)
- The Warlock runewords Authority and Void can be made, instead of using up the runes (#3733, thanks @x49QK2S25Jv)
- Worldstone Shards, Standards of Heroes and class ears now work properly on dungeon maps (#3738, thanks @x49QK2S25Jv)
- Evil Urns release their monsters again (#3739, thanks @x49QK2S25Jv)
- The Cow King and the Dark Elder have their own HD models again (#3740, thanks @x49QK2S25Jv)
- With the inventory locked, the stash and Cube hotkeys hold back only charms, not every item in rows 5-8 (#3741, thanks @x49QK2S25Jv)
- Skill tooltips show the right numbers and units, such as Raise Skeletal Mage's damage (#3746, thanks @x49QK2S25Jv)
- Items show their bonus to enemy magic resistance (#3747, thanks @x49QK2S25Jv)
- Rathma's second and third stages scale with the uber tier, as his first does (#3750, thanks @x49QK2S25Jv)
- Diablo Clone, Rathma and Lucion keep their resistances after each immune phase (#3751, thanks @x49QK2S25Jv)
- The Buff HUD shows Enchant and its time left (#3752, thanks @x49QK2S25Jv)
- A slow first answer no longer hides other players' account looks for the whole game (#3753, thanks @x49QK2S25Jv)
- The Chronicle no longer counts 15 uniques that cannot be found, so Uniques can reach 100% (#3758, thanks @x49QK2S25Jv)
- Maps that drop extra class items or shields can drop grimoires too (#3759, thanks @x49QK2S25Jv)
- Missing and placeholder texts filled in, such as Max Chains in every language and Hex Bane's effect length (#3760, thanks @x49QK2S25Jv)
- Raise Skeletal Mage's mages can shoot at levels 1 to 3 without a point in Skeleton Mastery (#3764, thanks @x49QK2S25Jv)
- Hell Spawns in Abaddon and Worldstone Keep Level 2 count as demons on Nightmare and Hell (#3765, thanks @x49QK2S25Jv)
- Corpse Explosion's gore disappears after 30 seconds instead of staying on the ground (#3766, thanks @x49QK2S25Jv)
- Qual-Kehk's hire list says which Barbarian has Might and which has Whirlwind (#3767, thanks @x49QK2S25Jv)
- The Horadric Cube's tooltip says "Right Click to Open" again (#3768, thanks @x49QK2S25Jv)
- Skeletons have their idle sounds back, and the uber organs their own drop sounds (#3769, thanks @x49QK2S25Jv)
- Restored missing chests, shrines, racks, scenery and teleport barriers on maps.
- Split Throw's outer axes cause Open Wounds, Crushing Blow, Blind and Slow, as in PD2 (#3777, thanks @x49QK2S25Jv)
- The Spire of Darkness and Catalyst altars play their sounds instead of a player emote (#3778, thanks @x49QK2S25Jv)
- Guests in a TCP/IP game see when they complete a season challenge (#3779, thanks @x49QK2S25Jv)
- The Buff HUD shows how long shrines and antidote, thawing and stamina potions last (#3780, thanks @x49QK2S25Jv)
- Five loot filters show rare and magic quivers by the same rules as other gear (#3781, thanks @x49QK2S25Jv)
- Charge refill, life steal cap, Orb of Fortification and Charge texts match what the game does (#3782, thanks @x49QK2S25Jv)
- Tooltips of Blade Sentinel, Death Sentry, Blaze, golems and others show the skill's real numbers (#3789, thanks @x49QK2S25Jv)
- Rathma's three uniques, such as The Third Eye, can now drop (#3791, thanks @x49QK2S25Jv)
- Loot filters no longer hide Wirt's Leg, Khalim's Flail and other quest items (#3792, thanks @x49QK2S25Jv)
- Bog Creatures on three maps hide under water again until you come near (#3795, thanks @x49QK2S25Jv)
- The weapon runeword Mania casts its Burst of Speed (#3796, thanks @x49QK2S25Jv)
- Fists of Fire's ring, boss fire novas and Lightning Sentry's bolt show in HD (#3797, thanks @x49QK2S25Jv)
- Howl's fear ends after 3 seconds again, and Shock Wave stuns (#3798, thanks @x49QK2S25Jv)
- Shift + Left Click on a quiver swaps your quiver again instead of taking off your bow (#3799, thanks @x49QK2S25Jv)
- Duriel, Siege Beasts and other monsters charge at full speed again (#3803, thanks @x49QK2S25Jv)
- Normal Terror Zone bosses at level 48 drop their own loot, not Nightmare's (#3804, thanks @x49QK2S25Jv)
- Monsters weakened by Static Field show their sparks in HD (#3805, thanks @x49QK2S25Jv)
- Inferno Sentry's flames now have their fire sound (#3806, thanks @x49QK2S25Jv)
- Hsarus' Iron Fist's set bonus and the Fallen Gardens map deal splash damage (#3809, thanks @x49QK2S25Jv)
- Council members in The Fallen Gardens and Urzael have the right names (#3810, thanks @x49QK2S25Jv)
- Dung Soldier packs in The Djinn's Domain have map life and map drops throughout (#3811, thanks @x49QK2S25Jv)
- /set-home, /played, /kills and the padlock work for names with accents, Cyrillic, Korean and more (#3819, thanks @x49QK2S25Jv)
- Gheed's map store no longer comes up short when a unique already dropped this game (#3820, thanks @x49QK2S25Jv)
- The Outer Void's first boss is random again right after starting the game (#3821, thanks @x49QK2S25Jv)
- Paging the Shared stash with a controller no longer runs into the Maps and Bossing pages (#3822, thanks @x49QK2S25Jv)
- The controller's Split Stack hint shows only for stacks it can split (#3823, thanks @x49QK2S25Jv)
- Stack tab clicks and inventory hotkeys keep working after you leave a game mid-action (#3824, thanks @x49QK2S25Jv)
- The Sacrifice Altar gives a Viper Amulet back when you close it (#3825, thanks @x49QK2S25Jv)
- /played and /accountstats no longer count the time your PC sleeps (#3826, thanks @x49QK2S25Jv)
- Curse Resistance also lowers a stronger curse that replaces the same curse on you (#3834, thanks @x49QK2S25Jv)
- An Amazon's Joust no longer raises her critical strike for the rest of the game (#3835, thanks @x49QK2S25Jv)
- An on-hit effect that ends during a Whirlwind hit no longer disturbs the others (#3836, thanks @x49QK2S25Jv)
- Metamorphosis no longer removes Holy Shield and Bone Armor (#3837, thanks @x49QK2S25Jv)
- Invaders can also drop Dusk Shrouds, Mythical Swords and tier 2 bolts (#3838, thanks @x49QK2S25Jv)
- Skeleton Archers have a picture among the pet icons (#3839, thanks @x49QK2S25Jv)
- Legacy graphics show Worldstone Shards, Demonic Cubes and Black Soulstones on the ground (#3844, thanks @x49QK2S25Jv)
- The new icons of Merman's Speed and Crackleshot keep their own colors (#3845, thanks @x49QK2S25Jv)
- Feral Rage, Shadow Master, Decoy, wolves and other tooltips match the skill (#3846, thanks @x49QK2S25Jv)
- The Kehjistan Marketplace map item has its right name again, not Kehjistan Wasteland (#3848, thanks @x49QK2S25Jv)
- Handheld PCs: the mercenary's new gear slots no longer lie over the text (#3849, thanks @x49QK2S25Jv)
- Bul-Kathos' Tribal Guardian looks like a Colossal Sword in the hand and on the ground (#3859, thanks @x49QK2S25Jv)
- One Handed Weapon Mastery widens the melee splash of two-handed swords in one hand (#3860, thanks @x49QK2S25Jv).
- Your controller choices in Options > Gameplay survive a launcher Repair (#3861, thanks @x49QK2S25Jv).
- Source installs work when the game or user folder has accented or non-Latin letters (#3862, thanks @x49QK2S25Jv).
- Source installs no longer refuse because a game in a folder with a longer name is running (#3863, thanks @x49QK2S25Jv).
- Characters with a Frenzy Barbarian or old Act 2 mercenary from before 0.10.0 load again (#3865, thanks @x49QK2S25Jv)
- Selling a Stone of Jordan in Hell no longer starts D2R's own Diablo Clone event (#3873, thanks @x49QK2S25Jv)
- With the inventory locked, Ctrl + click no longer moves charms from rows 5-8 to the stash or Cube (#3877, thanks @x49QK2S25Jv)
- Oblivion Knights and Rathma's void knights now cast their curses (#3879, thanks @x49QK2S25Jv)
- Inventory hotkeys: 'off' in single quotes works, and left-click stash binds sound right (#3880, thanks @x49QK2S25Jv)
- A corrupted map from a low area can become a unique map with its stats (#3883, thanks @x49QK2S25Jv)
- Invader skeletons use complete summon parts, weapons and bone color in HD and Legacy (#3884, thanks @x49QK2S25Jv)
- Levels gained as a guest in a TCP/IP game count for the season challenges (#3885, thanks @x49QK2S25Jv)
- The map's properties stay on screen in the Bitter Depths, where they still apply (#3886, thanks @x49QK2S25Jv)
- A Valkyrie Wing corrupted with +1 to All Skills no longer vanishes when you load (#3889, thanks @x49QK2S25Jv)
- Vendors no longer take the Shadow of Hatred, as with the other uber keys (#3893, thanks @x49QK2S25Jv)
- Enchant, Dark Pact and Skeleton Mastery tooltips match the skill (#3895, thanks @x49QK2S25Jv)
- Killing Diablo Clone opens a gold portal back to Harrogath, as in PD2 (#3901, thanks @x49QK2S25Jv)
- Fortified maps no longer stack, so none of them loses its fortification (#3902, thanks @x49QK2S25Jv)
- Iron Wolves can really wear orbs and Paladin shields (#3903, thanks @x49QK2S25Jv)
- Zhar the Mad and his mini-bosses drop skill charms again, as the map says (#3904, thanks @x49QK2S25Jv)
- War Cry's text no longer promises a stun, and Battle Orders' no longer promises stamina (#3905, thanks @x49QK2S25Jv).
- The Act 5 mercenary now spins during Whirlwind in HD.
- Corrupting Spellsteel, Pus Spiter or The Redeemer no longer makes requirements +155% (#3911, thanks @x49QK2S25Jv)
- Mendeln and Rathma walk into the portal they open when they retreat, as in PD2 (#3912, thanks @x49QK2S25Jv)
- Hosted checks now report which table changed its parity coverage (#3913).
- Curses and auras lower the resistance of immune monsters by half their value, not a fifth (#3919, thanks @x49QK2S25Jv).
- Smite can deal Crushing Blow to every monster its Melee Splash hits, as in PD2 (#3920, thanks @x49QK2S25Jv).
- Strafe's arrows, Mephisto's bolts and nova, and Blood Raven's fire are drawn as they hit (#3921, thanks @x49QK2S25Jv)
- Exploding Arrow's tooltip shows its main explosion's radius, and Dodge's says it works on missiles (#3922, thanks @x49QK2S25Jv)
- Armageddon's and Molten Boulder's tooltips no longer count a bonus their ground fire does not get (#3923, thanks @x49QK2S25Jv)
- Entering an uber area kills your mercenary instead of deleting it with all its gear. (#3927, thanks @x49QK2S25Jv)
- The Chronicle lists scythe uniques such as The Reaper's Toll under Polearms again (#3931, thanks @x49QK2S25Jv)
- Leap and Leap Attack look as slow as they are while you are chilled or under Decrepify. (#3932, thanks @x49QK2S25Jv)
- The automap of a map no longer shows lines of another map from an earlier game (#3933, thanks @x49QK2S25Jv)
- Shock Web and Fists of Fire tooltips show the damage they really do (#3934, thanks @x49QK2S25Jv)
- Fire Claws' tooltip no longer ends its firestorm line with "Mana Cost: %d" (#3935, thanks @x49QK2S25Jv)
- Raise Skeleton Archer's tooltip shows how many archers you can have (#3936, thanks @x49QK2S25Jv)
- Carrion Vine's tooltip shows its healing in life points, not percent (#3937, thanks @x49QK2S25Jv)
- The character screen shows the damage Dragon Tail really deals (#3945, thanks @x49QK2S25Jv)
- A controller can change the settings under Esc > Loot Filter (#3946, thanks @x49QK2S25Jv)
- A controller can go from the mercenary's boots straight to the inventory (#3948, thanks @x49QK2S25Jv)
- Legacy graphics show the boss barriers in the three dungeons as an iron gate (#3949, thanks @x49QK2S25Jv)
- What Sacrifice's explosions and dying vines leave on the ground goes away with the body (#3950, thanks @x49QK2S25Jv)
- Diablo Clone no longer loses all his life when a player leaves early in the fight (#3958, thanks @x49QK2S25Jv)
- Holding the mouse button with Ice Barrage, Holy Nova, Split Throw and more no longer stops at each kill (#3959, thanks @x49QK2S25Jv)
- The Assassin's finishing moves use up all charges, as in PD2 (#3960, thanks @x49QK2S25Jv)
- Vine and Shadow labels under the pet icons read right in every language (#3961, thanks @x49QK2S25Jv)
- Phoenix, Wind, Loyalty and Purity have their translated names on every base (#3963, thanks @x49QK2S25Jv)
- Table changes no longer need shared coverage count updates to pass parity checks (#3970).
- Assassin charge-ups hit more often with each charge, as in PD2 (#3972, thanks @x49QK2S25Jv)
- Attract and Confuse now use the extra curse slot from items instead of removing your other curse (#3974, thanks @x49QK2S25Jv)
- Iron Golem's tooltip shows the flat damage its attackers take (#3976, thanks @x49QK2S25Jv)
- Followers of packs in the Decaying Swamplands drop that area's loot (#3978, thanks @x49QK2S25Jv)
- Uber bosses no longer have immunities that PD2 does not give them (#3980, thanks @x49QK2S25Jv).
- Inferno and Arctic Blast tooltips show PD2's damage per second, not half of it (#3982, thanks @x49QK2S25Jv)
- Bosses of an uber area no longer lose all their life when a player comes back in (#3986, thanks @x49QK2S25Jv)
- Act bosses and map bosses that hit a Clay Golem are no longer slowed (#3988, thanks @x49QK2S25Jv).
- Every Dark Wanderer boss drops its shards, also with two alive (#3990, thanks @x49QK2S25Jv)
- Summon Tainted's tooltip shows the Resist Fire its aura gives at high levels (#3993, thanks @x49QK2S25Jv)
- Corrupted white quivers and throwing weapons no longer merge into plain ones (#3996, thanks @x49QK2S25Jv)
- A Paladin keeps an aura's own passive bonus while that aura is on (#3997, thanks @x49QK2S25Jv)
- Ears, Standards and Shards say which maps they work on in the Cube (#4000, thanks @x49QK2S25Jv)
- Nova, Frost Nova and Chain Lightning cast on striking hit around the target again (#4002, thanks @x49QK2S25Jv)
- Your own Firestorm and Fire Claws show their flames on the ground that burns (#4004, thanks @x49QK2S25Jv)
- The lightning rings in Lucion's arena show where they hit, also after a death or a late join (#4005, thanks @x49QK2S25Jv)
- The character screen's damage for Fire Claws counts the weapon too (#4006, thanks @x49QK2S25Jv)
- The character screen shows the attack rating charge-up attacks gain with each charge (#4007, thanks @x49QK2S25Jv)
- A mercenary no longer casts the Battle Orders of a Call to Arms it holds (#4008, thanks @x49QK2S25Jv)
- Curses from item charges show their real radius, and no bonuses they do not get (#4009, thanks @x49QK2S25Jv)
- Multiple Shot: the last monster an arrow hits takes as much damage as in PD2 (#4010, thanks @x49QK2S25Jv)
- Split Throw's returning weapons are visible (#4011, thanks @x49QK2S25Jv)
- Blade Fury: a split blade no longer hits the same enemy a second time right away (#4020, thanks @x49QK2S25Jv)
- Exploding Arrow: its extra explosions behind the target are drawn (#4021, thanks @x49QK2S25Jv)
- Drafted player notes keep the thanks to a contributor when issue numbers are taken out (#4024, thanks @x49QK2S25Jv).
- Holy Sword's parry sound plays once instead of twice (#4027, thanks @x49QK2S25Jv)
- Split Throw's weapons fly straight back instead of first sliding out of your hand (#4031, thanks @RuffDood)
- A TCP/IP guest who leaves with Split Throw weapons in the air no longer stops the host's game (#4032, thanks @RuffDood)

### 0.10.0-alpha (2026-12-25)


#### Fixes

- The character screen again shows PD2 damage for Vengeance, Double Throw, Dragon Talon and similar skills. (#1080)
- The rows of Esc > Loot Filter sit higher, so the profile list is centered in its band. (#3100)
- Bosses such as Zhar the Mad no longer crash the game with a Skills.cpp assertion when they cast auras. (#3497)
- Throwing fire, gas and cold potions no longer stops the game with an assertion. (#3502)
- Monsters Remaining now shows the exact count after clearing Phlegethon and other native maps. (#3504)
- Tyrael now lists Ascendants for hire before Diablo is killed. (#3531)
- Fixed a crash when moving with Genesis or Angelic footsteps on. (#3538)
- Split Throw throws your weapon, Double Throw shows both throws, and ricochets leave the monster hit. (#3560)
- /reply answers the last whisper, not a player named by its first word. Whispers are green. (#3567)
- /whisper no longer does nothing: it tells you to use /w. (#3567)
- Entering the red seal's wing of Zhar's Sanctum no longer stops the game. (#3569, thanks @RuffDood)
- The way back from each wing of Zhar's Sanctum leads to the portal you took, not to Zhar. (#3572)
- Zhar's Sanctum seals look closed until their tome is read. (#3573)
- Zhar speaks when you read his Sanctum's tomes. (#3574)
- Zhar's Sanctum travel portals are red in HD, as in Legacy. (#3575)
- Horazon's maps now use the magic find of the player whose missile or summon killed him. (#3580)
- Season Challenge progress is no longer lost when its save file is briefly locked. (#3581)
- Map and uber bosses, and other PD2 monsters, can now block, so some fights are harder. (#3607)
- Fire Wall, Blaze, trap bolts and other missiles last longer or reach further with level again. (#3607)
- Prime evils hit mercenaries and pets less hard; Cold Mastery fully works on broken immunes. (#3607)
- Cooldowns can drop below half a second, skeletons get shields again, two tooltips fixed. (#3607)
- Crushing Blow now hits 20 more map bosses at PD2's map boss strength. (#3609)
- Duplicated maps now spawn a second boss on the 12 maps where the affix did nothing. (#3609)
- Fortified map bosses give PD2's 25% extra drop and no doubled key or material rolls. (#3609)
- Dungeon monsters drop loot twice again, as in PD2. (#3609)
- Zhar, Diablo Clone, Rathma and Lucion levels no longer give extra trash drops. (#3609)
- "-% to Enemy Physical Resistance" now works on hits, from skills and newly made items. (#3610)
- Arrow and throwing skills now use their skill's attack rating, and Throwing Mastery's applies. (#3610)
- Monster missiles no longer count the monster's attack rating twice. (#3610)
- Arctic Blast, Inferno and Poison Creeper lower the resistance of the enemies they hit. (#3611)
- Corpse Explosion and Death Sentry's blast add the skill's physical and fire damage. (#3611)
- Death Sentry and Blade Sentinel drop extra Diablo II: Resurrected mastery and pierce bonuses. (#3611)
- Throwing Mastery no longer returns the thrown weapon on a critical strike, as in PD2. (#3611)
- Act 1 and Act 5 mercenaries no longer gain levels from +class skills and +skill tab items, as in PD2. (#3612)
- Werewolf and Werebear attack at PD2's speed: most setups are slower, weapon IAS counts most. (#3615)
- Dungeon, Djinn's Domain and Bitter Depths bosses now shower 30 or 60 extra items, as in PD2. (#3622)
- Many tiered map bosses and the dungeon final bosses can now drop a Horadrim Scarab. (#3622)
- Na-Krul now drops three random uniques, ethereal where the item can be. (#3622)
- Fortified maps now give double experience for every monster except map bosses. (#3623)
- Fortified maps and maps with bonus-drop affixes now give their extra drops, which never came. (#3623)
- Raised monsters no longer roll for keys and other special drops. (#3623)
- Unique maps can now drop from any monster in a map, more often from map bosses. (#3623)
- Horazon has a 10% chance to drop a unique map. (#3623)
- Monsters in the second map Horazon opens are no longer immune to any damage type. (#3623)
- Terror Zone monsters can now drop a tier 1 map, as in PD2. (#3623)
- Hell Mephisto now drops the Prime Evil Soul in 1 of 56 kills, down from about 1 in 21. (#3623)

#### New

- Alpha League has an in-game Challenges list in the Esc menu, with how-to for each. (#3495)
- Alpha League now records Season Challenge progress beside your saves. (#3507)
- Guests in a hosted Alpha game now earn map boss and Hell Baal challenge credit too. (#3508)
- Alpha League Season Challenges now count solo Uber clears, Colossal Ancients included. (#3509)
- Alpha League shows Season Challenge reward slots in Inventory > Cosmetics. (#3510)
- Complete all six Alpha League Season Challenges to unlock the Black Invader Portal. (#3522)
- Map entrances show the opener's Chronicle gold or Black Invader portal look. (#3523)
- Archangel's Wake: a town portal look with white-gold wings around a violet opening. (#3541)
- Whisper players in any League game: /w, their PD2R username, your message. Answer with /r. (#3567)
- League has global chat: /g to talk, /g off to hide it, plus /block, /countdown and server notices. (#3597)
- Account looks come from a signed grant tied to your PC, so they also work offline. (#3602)

#### Changed

- Development installs reuse finished Cosmetics panel art instead of rendering it for each install. (#3499)
- Standard players can preview locked Alpha rewards and see how to unlock them in Alpha.
- Genesis testers unlock Silver Smoke footsteps after their first accepted character save.
- Account looks come from the launcher; a look you lose stays chosen and returns when owned. (#3536)
- The Angelic Portal is retired; monster kill counts stay as they are. (#3537)
- Angelic Footprints: a white-gold footsteps look for accounts that own it.
- Angelic Wings: white-gold wings on the back, a Back look for accounts that own it.
- TCP/IP players see each other move again, and a guest's looks, title and badge show once it walks.
- 53 uniques show their own HD inventory picture instead of their base item's. (#3579, thanks @RuffDood)
- Important server notices show as one small line at the top of the screen, not a large box. (#3599)
- In multiplayer your game now checks another player's account look itself before drawing it. (#3603)

#### Added

- Other players see your Angelic Wings once the account service verifies them for that game. (#3540)
- Other players see your account looks once the account service verifies them for that game. (#3540)
- Short HD chat messages can show the sender’s title and badge together.

#### Fixed

- Several Archangel's Wake portals now show at once, and account footprints also show in towns. (#3603)
- Remove the extra D2R mercenaries from hire, the Frenzy Barbarian included; hired ones stay (#3608)
- Bring back the Nightmare Defiance mercenary and name each Act 2 mercenary's aura correctly (#3608)
- Stop cube rerolls and sockets on corrupted items and gem rerolls of stacked magic maps (#3608)
- Fix the Hustle armor runeword, which made D2R's version instead of PD2's (#3608)
- Fix Splashing on cube-made dungeon maps (#3608)
- Remove clubs and Assassin claws from gambling, as in PD2 (#3608)

### 0.9.0-alpha (2026-12-17)


#### Fixes

- Assassin sentries keep elemental damage bonuses but no longer inherit caster pierce. (#3364)
- Remove ladder-season restrictions from set and unique items. (#3425)
- Loot filters highlight useful skill rolls and runeword bases across all seven profiles.

#### Installation

- Show up to 64 ground labels by default with mouse and keyboard (#3446).
- Loot filters can show colored light beams over matching drops.
- Open Death Recap beside Continue to inspect damage and attackers before reviving.
- Death Summary now shows debuffs and overkill and is available only while dead.
- Destroyed Veiled Portals in Lucion's fight now vanish after their death effect.
- Mendeln's Blood Golems now walk to him and heal him on arrival; kill them first to stop the heal.
- Rathma and his bone clone stand upright, move more naturally and carry blue hand flames.
- The Spire of Darkness darkens the map again in HD and clears when it ends or you leave.
- The Keys of Terror and Hate show the game's stock key icon again.
- Loot filters beam gold uniques, green sets, orange runes and map drops by value (#3464).
- Loot filter light beams are wider and taller so drops stand out.
- Ground item labels now show in front of loot filter light beams.
- Esc > Loot Filter adds a Light Beams checkbox, and each control there has a hover tooltip.
- Alpha League tells the launcher when you enter and leave a game, so saves can sync after Save and Exit.
- Prepares the Alpha League as a separate PD2RLeague profile built from the same release (#3473).
- Test slot installs record their rollback mod folder, and verified closeout deletes it.
- Keep loot beams anchored to drops and control beams and glows separately (#3478).
- Add PD2's rare alternate inventory skins to 23 uniques (#3479).
- Keep death penalty lines clear of "Press ESC to continue." on the death screen.
- Chase drops, high-value runes, and high-value Uber and boss drops now use white loot beams.

### 0.8.1-alpha (2026-12-14)

- Inventory no longer shows Cosmetics cards over its grid after starting another game (#3439).
- Fixed loot filter rules and custom drop sounds in packed installs.

### 0.8.0-alpha (2026-12-15)

- Packed mod installs now load the same plugin data as loose installs.
- Releases now check the packed size and build a standalone manual package that needs no launcher.
- Nightmare Fire Enchanted monsters explode on death for a third of the base, as in PD2, not half.
- Belt potions now work during Whirlwind and other uninterruptable skills, as in PD2 (#3380).
- Town healers cure Battle Cry, Open Wounds, freeze and chill again, as in PD2 (#3381).
- Monster targeting no longer stops at 55 tiles before the monster's own range, as in PD2 (#3382).
- Mercenaries get the full XP of their owner's kills again, but never level past their owner.
- Werewolf, Werebear and Vampire Form stay on when you travel to another act, as in PD2 (#3385).
- Your DPS meter counts mercenaries, summons, Open Wounds, and Crushing Blow, also in TCP/IP (#3386).
- Restore Blind, Slow, Open Wounds, and Crushing Blow on outer Multiple Shot arrows (#3391).
- Cosmetics adds Footsteps, a controller menu tab and Legacy view; /aura and /portal only report.
- TCP/IP guests verify from the Cosmetics tab and show their chosen backlight to the host.

### 0.7.0-alpha (2026-12-14)

- Cross-act portals and Zhar's blue portal now show their Legacy colors in HD.
- TCP/IP guests can move nonstacking gear and charms from the stash to the Cube.
- TCP/IP guests can use Ctrl + Shift + right click to move items to and from a carried Cube.
- TCP/IP guests can Shift + left click to identify items in their backpack or Cube.
- TCP/IP guests can Cube stash stacks, identify Personal stash items and hear Cube moves.
- TCP/IP guests can move rings, amulets and jewels from stash to Cube through the backpack.
- TCP/IP guests can Shift + right click to move ordinary items into and out of the stash.
- TCP/IP guests can send stash stacks to the Cube with LB + RB + A, and RB + A merges its five.
- Leaving a game with a stash transfer queued no longer blocks LB + RB + A in the next game.
- TCP/IP guests now see Monsters Remaining for their own area.
- Guests can reroll unique and set items with a Demonic Cube in TCP/IP games.
- TCP/IP guests can use the Sacrifice Altar, sharing one attempt per Lucion kill with the host.
- TCP/IP guests can open a map from a stack and keep the remaining maps.
- Level 99 guests now receive their aura when they join or respawn in TCP/IP games.
- TCP/IP guests can now see countdowns for supported buffs on player-hosted games.
- Blade Fury blades that split off a hit now show for every player in TCP/IP games.
- Ormus's reward ring now shows its corruption on the ground when your inventory is full.
- Updated the TCP/IP guest audit for item transfers, map displays and game cleanup.
- TCP/IP guests can quick-deposit into Maps and Bossing stacks and see the destination glow.
- TCP/IP guests can merge stacks by hand on the Maps and Bossing tabs.
- TCP/IP guests can top up backpack stacks by mouse from Gems, Materials and Runes.
- TCP/IP guests take up to 50 units at a time from Maps and Bossing stacks.
- Ctrl-click and Shift-right-click work again in Maps and Bossing for hosts and solo players.
- LB + RB + A sends up to 50 Maps currency to the Cube without changing the selected base.
- Invader loot rolled at death now uses the right player's magic find for missile and pet kills.

#### Fixes

- Fix a missing sprite that caused an assertion when casting Teleport. (#3202)
- Fixed an assertion after the corruption test command rolled an amulet.
- Failed socket and stash stack splits no longer duplicate items on retry.
- Ctrl-click splits stacks smoothly without cursor or tooltip flashes (#3294, thanks @RuffDood)
- Lucion’s Royal Fire now starts the same sequence for returning hosts and fresh guests.
- Torajan nests can spawn their full number of monsters again in a new game.
- Leaving a Dark Wanderer boss alive no longer gives an unrelated monster shards in the next game.
- Purgatory now shows the ethereal equipment bonus for TCP/IP guests.
- A recent avoid can no longer block a player's first avoid in a new game.
- Lucion now starts his dash correctly after you leave a game mid-dash and rejoin.
- Vengeance chain bursts no longer carry over between games or hide new bursts.
- TCP/IP guests now see the host's map properties, including in Horazon's second map.
- Unlock account-wide auras with solo Tier 2 boss kills and choose one with /aura. (#3325)
- Guest pets now count toward their owner's Item Quantity and extra map drops.
- Restore missing Legacy overlay animations and HD effects for skills and auras. (#3337)
- The Sacrifice Altar leaves your amulet in its slot while you hold another item.
- The Warlord of Blood runs PD2's arena AI again instead of standing idle.
- Adds Infernal Descent, a Demon Warlock meteor that drops three Demon Imps where it lands (#3360).
- Summon Tainted and Infernal Descent imps now inherit the Warlock fire mastery.
- A new Iron Golem drops the old golem's item, and dropped Iron Golem items can be picked up.
- Open Wounds now stacks separately for each attacker, so co-op players no longer share three stacks.
- Split Throw now applies its enhanced-damage bonus and synergies to the axes.
- Infernal Descent imp fireballs gain +5% per Blood Boil level and +10% per Demonic Mastery level.
- TCP/IP guests can Ctrl-click to place one item from a held stack on supported hosts.

### 0.6.0-alpha (2026-12-12)

- Added new skill icons for 20 player abilities in HD and Legacy graphics.

#### New

- Characters at levels 20 to 24 now get PD2's experience for killing higher-level monsters. (#2026)

#### Fixes

- Fix a client assertion when Mind Blast stacks begin or expire. (#2851)
- Keep prime evils immune to Slow during chained hits (#2882).
- Startup no longer logs a missing hellcaves_palette.ds1 resource.
- Correct the Warlock rebalance proposal to the static decode of D2R's Warlock functions (#2983).
- Documents how the Warlock's skills work inside the game, as groundwork for its rebalance (#2984).
- Document Warlock runtime checks for Echoing Strike, hexes, demons, and sigils.
- Document targeted Warlock checks for Echoing Strike damage and Bind Demon targets.
- Fix Flame Wave burn, grimoire affixes, Cleave, pet formulas, and Abyss cooldown (#2986).
- Scale Warlock defenses, Bind Demon tiers, and Mirrored Blades with hard points (#2987).
- Scale Lethargy and Death, set Rancor to 100%, and reduce Death's explosion (#2988).
- Boost Goatman damage, rebalance Tainted Fire Ball, and trim Blood Oath pet bonuses (#2990).
- Lower the upper damage brackets for Tainted Fire Ball (#2990).
- Let grimoires roll Warlock charges and exclude throwing knives from tree affixes (#2991).
- Warlocks gain 2.25 mana per level, up from 1.5, and higher-tier grimoires get 3 sockets (#2991).
- Give Dreadfang splash and trim Ars Al'Diablolos and Horazon set bonuses (#2991).
- Warlock Bind Demon can no longer bind bosses, boss-fight summons or event spawns (#2992).
- Allow Bind Demon to bind eligible PD2-only demons, including map Goatmen (#3013).
- Keep stock D2R bound-demon values and use them for added demon types (#3022).
- The 2.5D cache now prunes itself in the background when the disk has under 150 GB free.
- Fix an assertion when a map Fallen Shaman finds a corpse it cannot resurrect. (#3053)
- Iskatu has new original art in HD and Legacy: a dark blue scaled shaman beast.
- Esc > Loot Filter now opens Pyre Loot Filter for Classic and Expansion characters too.
- Zhar's HD spells now show Barrage bolts, Strike fireballs, lightning rings and blue meteors.
- Show the active Pyre Loot Filter profile when reopening the panel with a controller. (#3115)
- King Leoric has new HD and Legacy art.
- Art tools now use the toolkit's AssetKit (renamed from HDKit); the toolkit pin moves up.
- PD2 Resurrected now supports D2RLoader 1.4.0-beta only; 1.4.1-beta is not supported.
- Map item tooltips show the immunities of the native maps' monsters and bosses, all six damage types.
- Crushing blow takes a thirtieth of a map boss's life, as in PD2 (#3131).
- Fix skill description assertions when inspecting items with melee splash. (#3156)
- Fix Blood Warp's missing legacy overlay sprite by using the Teleport effect. (#3202)
- Socketing a held gem or rune stack no longer ends the game; it splits, then sockets one (#3239, thanks @RuffDood)
- Tier 4 dungeon barriers now open when their boss dies. (#533)

#### Bug Fixes

- The Ashen Plains boss and the dark Djinn boss no longer crash the game when they cast their bolt (#3132, thanks @RuffDood)
- Hovering Shadow Master or Shadow Warrior no longer crashes the game.
- Fists of Fire's meteor, its charge burst, and Claws of Thunder's charge-3 bolts no longer crash the game.
- Assassin charge-ups gain, lose and apply charges on their hit as in PD2. (#3143)

#### Skills

- Blaze gives Phasing while active, as in PD2 Season 14: walk through monsters (#3144).
- Hovering golems, bone walls, Valkyrie and other summon skills no longer risks a game crash.
- Lucion has new HD and Legacy art: winged, three-tailed, in charcoal, bone and tarnished gold.
- Lucion's Veiled Portal now shows the black portal effect in HD graphics.
- King Leoric summons skeletons again, with his new art.

#### Fixed

- Fortified map monsters now drop keys twice as often, as in PD2. (#3176)
- Restore Pure Demonic Essence rolls to eligible native map bosses. (#3178)
- Diablo Clone's portal now lands at the original PD2 fortress spawn.
- Zhar the Mad has new HD and Legacy art: robed spellweaver with a violet crystal staff. (#3188)
- Lucion's dash plays its run animation again in HD.
- Restored the ring of fire from Sharptooth's Armageddon impacts. (#3227)
- Fix Raise Skeleton and Decoy tooltip assertions while preserving their damage lines (#3241).
- Updated the toolkit used to build the mod (#3242).
- Run upstream parity and stock data checks without installing either game. (#3244)
- Simplified data checks and fixed two optional 2.5D build checks. (#3245)
- Replaced stale game checks with live observations and automated data checks.
- Add GitHub-hosted parity and unit checks for pull requests, including external forks.
- Pull requests now use GitHub-hosted parity and unit checks, including contributions from forks.
- Verify hosted pull request checks and prepare the release check cutover.
- Speed up hosted PR checks with incremental portability scans and parallel builds.
- The Warlord of Blood wears new black and gold armour in HD and Legacy.
- Rathma's bone form and clone now share a new HD model, blue flames and Legacy sprites.
- Na-Krul now has original artwork and animations in both HD and Legacy.
- The Cistern Bloater now has its own green, ribbed body in HD and Legacy graphics.
- The Writhing Deceiver now has original HD and Legacy art in the Imperial Palace.
- Iskatu moves, attacks, casts, recoils and falls more naturally in HD and Legacy.
- Zhar the Mad now falls forward in his death instead of folding inward like paper. (#3269)
- Rathma and his bone clone now leave spectral blue flames that match their aura in HD.
- Fixed black gaps in the HD paving beside the ramp in Shadows of Westmarch.
- Gave the Cistern Bloater heavier steps, clearer attack cues and a grounded death pose (#3282).
- Lucion now shows his Nova waves and Punish warnings in both HD and Legacy.
- Lucion's HD Nova waves now show clearer gaps between lightning bolts at both speeds.
- The Rejuvenation Potion tooltip now shows that it restores 35% of life and mana.

### 0.5.0-alpha (2026-12-08)


#### Changes

- Add a layout check that stops new oversized docs, broken paths and unlisted tools (#2863).
- Refresh agent rules, the docs index and stale doc paths (#2864).
- Build plugin sources in sorted folder order, ready for folder-based CMake lists (#2865).
- Build plugin sources from folder globs and native checks from one shared loop (#2866).
- Split the core-rules and PD2 patch-table ledgers into one file per section (#2867).
- Item rules register themselves in their own ordered list, with no change in game (#2868).
- Pin d2rAI-toolkit to d181109e for the deviation folder reader and CI pin helper (#2869).
- Split the deviation list into one file per section under docs/deviations/ (#2870).
- Write release notes once, to release/notes/, and drop the duplicate docs copies (#2871).
- Move single-skill declarations out of skill/common.h into their rule files (#2872).
- Register the parts of core-rules, core-events and core-ui through one shared part registry (#2873).
- Back up removed companion plugins during installation (#2875).
- CI runs the pinned toolkit's pin helper; the local copy is gone (#2876).
- The docs-only gate check uses the toolkit classifier; the local copy is gone (#2877).
- Use the shared toolkit for release rehearsal, release validation and install target checks (#2878).
- Fork PR approval and the runner guard use the toolkit helpers; the local copies are gone (#2879).
- Add the HD remaster research docs and pilot archive record (#2918).
- The 2.5D build uses stored per-tile repaint art where its manifest names a tile (#2920).
- Add a tool that cuts repainted map sheets back to colour-locked, gated 4x tile art (#2921).
- Add the map remaster guide planner and the Codex generation runbook (#2922).
- Register the recovered Ancestral Trial pilot art for the 2.5D map remaster (#2924).
- Register the Ruined Cistern repaint art for the 2.5D map remaster (#2925).
- Register the Torajan Jungle repaint art for the 2.5D map remaster (#2926).
- Qualify the map remaster on six odd tile classes and add `--keep-rim` for painted edge lines (#2927).
- Register the Act 1 graveyard, Skovos and library repaint art for the 2.5D map remaster (#2929).
- Register the Act 1 crypts and monastery repaint art for the 2.5D map remaster (#2929).
- Art generation no longer files or stops on another batch's in-flight sheet (#2929).
- Act 2 remaster plan: 6 batches, 312 guide-sheet slots planned, no generation yet (#2930).
- Act 2 maps get the HD remaster art (#2930).
- Register the Act 3 repaint art for the 2.5D map remaster (#2931).
- Act 3 remaster plan: 6 batches, 247 sheets, ready for generation (#2931).
- Act 4 art remaster plan and guide sheets prepared (#2932).
- Register the Act 4 repaint art for the 2.5D map remaster (#2932).
- Act 5 siege and town remaster plan: 4 batches, 221 guide-sheet slots planned, no generation yet (#2933).
- Register the Act 5 siege, fortress, Westmarch and barricade remaster art (#2933).
- Register the Act 5 ice repaint art for the 2.5D map remaster (#2934).
- Act 5 ice and Baal remaster plan: 3 batches, 76 sheets, ready for generation (#2934).
- Add the PD2 new art remaster plan: 12 batches, 642 sheets (#2935).
- Add a read-only report of remaster coverage and metrics for every map layout (#2937).
- 2.5D dungeon maps keep their ambient fill, so the floor past the player is no longer black (#2944).
- The 2.5D install never starts Real-ESRGAN: an upscale-step miss or missing devices.json stops it with an error (#2970).
- Stop the hosted portability check flagging the roadmap artwork (#2982).
- The 2.5D cache prune keeps the newest map export and its upscale that the art tools read (#3015).
- The art ledger records the map exports each call used, and the cache prune keeps them for 7 days (#3017).
- Pin d2rAI-toolkit to 58682560 for the save writer and test-character tools (#3030).
- Seven more Act 2 maps and one Act 3 map get remastered art (#3041).
- 2.5D dev installs stop with an error when the mod's model_lod_desc.bin is older than the images (#3043).
- Flat one-colour floors take remaster art; three more maps get it (#3049).
- Slot and dev installs link the built 2.5D maps instead of rebuilding them (#3054).
- Pin d2rAI-toolkit to bd7a05cc so HDKit map renders default to anti-aliasing off (#3060).
- Give frozenriver2 and frozenriver3 the remastered Ancestral Trial art (#3065).
- Build the 2.5D maps faster: a quicker art colour bleed and the biggest maps first (#3090).
- Add a build route and source config for original Iskatu art in HD and Legacy (#3098).

#### Fixes

- 2.5D maps now draw every floor tile variant, not one picture per floor tile (#2919).
- Add pd2_art_qa, which compares legacy, stock 4x and remastered map art and reports the remaster metrics (#2923).
- HD Horazon's Memory and Djinn maps draw the arches under platform edges again (#2941).
- HD Frozen Forest and other cliff maps no longer show pale slabs over stacked cliff faces (#2952).
- HD maps draw partial floor tiles only where classic does (descend's pit and void) (#2953).
- Remove the light lines where repainted wall and roof pieces meet on every remastered map (#3018).
- 2.5D maps no longer show thin dark lines along the tile grid across walls and props (#3019).
- Map art registration no longer rejects right-sized paintings of cells with a stray speck (#3037).
- Remove pale vertical edges at remastered wall joins, such as the Sanctuary arch (#3045).
- Siege 1 and Siege 2 (Act 5) now take their remaster art (#3047).
- The Iron Golem and its item now carry over into the next game (#3050).
- Every stacked golem now comes back in the next game (#3056).
- 2.5D map builds pass again: the model LOD table now matches the grid-line fix (#3067).
- Innocence and the other skill-on-equip items no longer crash loader 1.4; Blade Shield works (#3069).
- The fog haze on PD2 maps fades out softly, with no blocky tile edges or washed pillar feet (#3079).
- PD2 maps show their classic fog haze again, so Diamond Gate's floor fades into the clouds (#3079).
- Urzael in Shadows of Westmarch fights again with PD2's skills instead of standing idle (#3080).
- 2.5D roofs, tents and cliffs no longer show black stripes, and Phlegethon's floor has no seam lines (#3081).
- Poisoned Well 2.5D floors draw PD2's real bridge and bank tiles instead of black diamond holes (#3082).
- PD2 maps no longer show green diamond tiles in legacy graphics (#3083, #3087).
- Poisoned Well no longer hangs when you switch to legacy graphics (#778).

#### Maps

- Repaint PD2's own maps (Ashen Plains, Hellcaves, Kyovoshad, Descent and more) in HD art (#2935).
- Remaster the PD2 map artwork: sharper, repainted floors, walls and props (#2938)
- Remastered 2.5D tiles: ice walls painted, lava cracks keep their glow, 128 squeezed tiles fixed.

### 0.4.1-alpha (2026-12-06)

- Fixed the Cube hotkey and LB + RB + A sending stash stacks past 50 to the Cube, which lost units in a transmute (#2899).
- Fixed a crash when a missile hits a unit with item events, such as an Iron Golem made from an item (#2965).

### 0.4.0-alpha (2026-12-05)

- `/set-home 0-5` picks the town a character starts in when joining a game.
- Pad LT/RT work again after the stash closes on death or a close-all (#1676).
- Cleared 6 more data validation errors without changing how the game plays (#171).
- Cleared 12 more data validation errors without changing any drops (#171).
- Cleared the last three data validation errors without changing gameplay (#171).
- Builds, installs and releases now stop on any data validation error (#171).
- Cleared 19 more data validation errors without changing how the game plays (#171).
- Modkit validation no longer flags Invader item art, book names or Nova's plugin targeting (#171).
- Fixed Iskatu and Sharptooth orbs' magic damage type and two missing monster names (#171).
- Crafted items no longer add +10 and +3 per affix to their level requirement, as in PD2 (#1866).
- Documented that each cast keeps its own Next Hit Delay. (#2011)
- Restore the green full-set glow for level 99 characters in HD. (#2082)
- Animate both bow draws and releases when Decoy uses Strafe. (#2156)
- The zone info shows the area's level, map area level included; map info no longer repeats it (#2194).
- Fixed a crash when creating a game after gear durability changed in the last one. (#2257)
- The Ruined Cistern hydra's bone spears now show in HD (#2261).

#### Fixes

- Fixed War Cry's HD shockwave to follow its damaging missiles (#2278).
- Makes the Warlord of Blood fight again with his PD2 attacks, blinks and arena immunity (#2295).
- Block Cloak of Shadows in the same playable uber and map areas as in PD2 (#2298).
- Demonic Cube rerolls keep the bonuses of socketed gems and runes without a reload (#2312).
- Flags any automap table change outside PD2R's own rows in the table-diff gate (#2341).
- The 2.5D map cache keys each build step by only the code it runs, so unrelated tool edits rebuild nothing (#2505).
- A dry-run report of the 2.5D cache shows unused builds; deleting them needs an explicit flag (#2506).
- 2.5D map art installs in about 9 GB instead of 22 GB, with a smaller download (#2507).
- Show the Secret Cow Level by name in Terror Zone announcements. (#2532)
- Plugin DLLs now rebuild byte for byte from the same source and version (#2537).
- PD2 Resurrected bundles Cast Triggers from D2R Tools for the loader 1.4 migration.
- Fixes 2.5D maps cutting off other areas' automap marks when they add automap rows (#2563).
- Keeps PD2R safely off on an unsupported game or loader version instead of crashing (#2614).
- Players keep an amulet left on the Sacrifice Altar page even when the altar is off (#2667).
- Update D2RLoader before the mod and back up your characters first: saves are one-way (#2678).
- Loader 1.4.0 support: parts run again on the verified game image (#2680).
- The loader's config now sets mercenary gear drop on rehire, Item Stat Ranges, gold pickup and shared gold payments to PD2 behaviour.
- Mercenary Drop On Hire and Item Roll Ranges are no longer bundled; the loader's own options replace them.
- Controller-bound left auras stay selected when joining a TCP/IP game.
- The Item Roll Ranges row is gone from Options > Gameplay.
- Supports any D2RLoader 1.4.x, prereleases included; 1.3.1 is no longer supported (#2688).
- Fixed a crash at Save and Exit on loader 1.4: the loader now frees gem and rune stat lists itself.
- Loader 1.4.0: inventory lock, Rathma's shared poison and invader gear at spawn work again (#2689).
- Crushing blow, boss auras and Rathma's shared life run again on loader 1.4 (#2689).
- Personal stash gold above 2,500,000 is lost on load: the personal cap returns to 2,500,000 (#2693).
- Stash gold per tab is now set by the loader (25,000,000) instead of a PD2R patch (#2693).
- Charms work only in inventory rows 5-8 again on loader 1.4, with the red tint in rows 1-4 (#2694).
- On loader 1.4, stacks go into the Gems, Materials and Runes tabs whole again (#2694).
- Bind And Summon is back as a rewrite that no longer crashes the game when it closes (#2701).
- Engine memory pools are now grown by the loader instead of a PD2R part (#2704).
- Fixed the inventory padlock for TCP/IP hosts and guests (#2710).
- Pyre Loot Filter, Pyre Stash Search and Controller QOL Updates now use their loader 1.4.0 builds.
- Auras on the left skill work again on the new loader, including with a controller.
- Gold pickup near the player now uses the loader's own pickup instead of a PD2R rule (#2717).
- Leaving a game no longer logs a false 'sockets: no host channel' warning (#2719).
- Restored map properties in the right-side automap panel on Loader 1.4 (#2724).
- The Controller QOL aim reticle is off on loader 1.4.0, which stops a fault every frame (#2726).
- Loader 1.4 no longer hangs at "Preparing new model files" on a full install with the 2.5D maps (#2732).
- Upstream D2RLoader and PluginSDK request drafts now live in one docs folder for batch sending.
- Maps and Bossing stash tabs are now available in Legacy graphics.
- Prevent startup hangs after updates change 2.5D map models (#2736).
- The table-diff gate now catches table rows appended past PD2's count for a repeated key (#2754).
- The 2.5D install no longer deletes an older map build that a game slot still uses (#2757).
- Demonic Cube rerolls of uniques with built-in sockets no longer fail at random (#2769).
- Demonic Cube rerolls no longer lose the gems, runes or jewels socketed in the item (#2770).
- Legacy stat and skill buttons light up again when unspent points become available.
- Magic arrows and bolts no longer convert in the Horadric Cube, as in PD2 (#2781).
- Rathma's first level opens its ghostly portal to Mendeln again (#2785).
- Fixed stale Sacrifice Altar confirmations after changing games (#2789).
- Map event notices now reach every player in a TCP/IP game.
- Save home town preferences in the mod's shared player database. (#2793)
- Save and sync unranked monster kills in authenticated TCP/IP games. (#2794)
- Added /played and /age to show character playtime and age.
- Restored /kills, /deaths, and /allstats for single-player and authenticated TCP/IP characters.
- Restored /noexp to toggle kill experience for the current character.
- Use /accountstats to see your profile's lifetime softcore or hardcore totals.
- Give Tier IV dungeon maps purple icons and every unique map its own artwork (#2810).
- Renamed the unique map stash tab from V to U (#2811).
- Give managed characters stable IDs and authenticate direct TCP/IP joins. (#2812)
- Guard against stale Legacy textures when changing graphics modes or leaving a game. (#2826)
- Fix invalid Legacy stash tab sprite frames when switching graphics.
- Draw the HD Invader portal as a see-through dark portal with a black rim, as in Legacy. (#2833)
- The pinned toolkit now includes HDKit for editing HD sprites, effects and particles.
- The 2.5D maps now draw both faces of north-corner walls, as legacy does.
- Fixed dark floor tile seams in the verified Ancestral Trial and Ruined Cistern layouts.
- HD floors on every PD2 map no longer show dark seams where floor tiles meet.
- Restored HD tree canopies and walls that the 2.5D scene cap dropped on seven outdoor maps.
- Fixed a rare crash after melee hits with crushing blow, open wounds, slow or thorns gear.
- Delirium's Delirium Form and Cow King's Leathers' Cow Form oskills now survive a save and reload.
- Saves played on 0.4.0 can't go back to 0.3.x; back up saves and spend personal-stash gold over 2.5M first.
- Tools read the shared PD2 extract without a worktree junction, so removing a worktree no longer empties it.

### 0.3.2-alpha (2026-12-02)

#### Changed

- Release PRs are prepared by one command or workflow, which never publishes (#2447).
- Put the 2.5D map cache under PD2R_CACHE when PD2R_25D_CACHE is unset (#2558).
- Verify mercenary gear protection before loading characters (#2615).
- The Desecration guide now points to the Sacrifice Altar's panel, not the Horadric Cube (#2625).
- Require CI to run every native plugin check (#2627).
- Bug, feature, parity, test and visual reports now ask one question; the rest is optional (#2632).
- The map cube recipes deviation now says core-events runs the 23 op-30 rows (#2650).

#### Fixed

- In a hosted game, a joined player's cube recipe on a stack keeps the unused units (#2129).
- Fixed Amazons freezing after a dodge or avoid (#2581).
- Stash deposits and socketing from a stack no longer lose items when a move cannot finish (#2616).
- A manual install keeps both custom save folders even when the companion or map step fails (#2617).
- Stash settings repair keeps a quoted add_shared_tabs or set_materials_limit key valid (#2618).
- A stash hotkey bound to a left click now needs the stash open, as the right-click bind does (#2619).
- A stack taken out of the stash is no longer lost after a failed stash read or a closed stash (#2620).
- Check a cached 2.5D map image tree is whole and matches the map files before reusing it (#2621).
- Switch both 2.5D map image links together, and keep the old ones if either switch fails (#2622).
- 2.5D map stage manifests now record the preset tables they read and the real MXL commit (#2623).
- Many stash items that cannot go home no longer write a log line every second (#2631).
- Fixed the Core Rules game checks so they load and check the skill install summary again (#2635).
- Stash tabs now stop a stack at D2RCore's own materials limit, so a top-up never loses runes or gems (#2656).
- A joined player's partial-stack transmute keeps the whole stack if they leave before it runs (#2658).

### 0.3.1-alpha (2026-12-01)


#### Changed

- Let the PD2 install and shared cache live on any drive or path (#2521).
- CONTRIBUTING.md is now a single entry point for contributors.
- Fixed the automap drawing only a few walls in Act 1 wilderness and other areas.
- PD2 map levels such as Hellcaves and Djinns Domain draw their walls on the automap again.
- PD2 map levels draw the right floor and wall tiles where several tile files share a tile.
- Warp corridor walls such as Kanemith Dungeon's ice cliff now draw in the HD view instead of black.

### 0.3.0-alpha (2026-11-30)


#### Maps

- Add a hidden test level for PD2's original Dclone map, reached only by cheat command. (#2321)
- Build a sharper 4x version of the hidden Dclone test level's tile art. (#2323)
- Light the hidden Dclone test level with its classic ambient, player light and torches. (#2324)
- Draw the hidden Dclone test level's own floor tiles on the minimap. (#2325)
- With the test overlay installed, a Ruined Cistern Map cubed with El opens PD2's original layout. (#2326)
- With the test overlay installed, the Dclone key opens the original Pandemonium Fortress. (#2328)
- The Arcane, Kurast and Canyon maps now ship in 2.5D at 4x, every layout. (#2329)
- The River of Blood, Ice and Throne maps now ship in 2.5D at 4x, every layout. (#2329)
- The Tomb, Graveyard and Pandemonium maps now ship in 2.5D at 4x, every layout. (#2329)
- The Lost Temple (Spider Map), Library and Skovos Stronghold maps now ship in 2.5D at 4x, every layout. (#2329)
- The Jungle, Royal Crypts and Halls of Torture maps now use PD2's layouts, every variant. (#2329)
- The Sewers map now ships in 2.5D at 4x, all three layouts. (#2329)
- PD2's Mesa, Palace and Monastery maps are back, with the Ashen Plains and Dark Temple layouts. (#2329)
- Data prep for the original unique and T4 maps in 2.5D: their DT1 tile files and masks. (#2330)
- The original PD2 unique and Tier 4 layouts are staged as test levels. (#2330)
- Keep blacks and the void black on the hidden Dclone test level. (#2342)
- The hidden Dclone test level draws its walls on the minimap. (#2346)
- Fix a crash on warp into the Imperial Palace Boss 2.5D test level. (#2350)
- The Desert, Imperial Palace, Poisoned Well and Descent maps use PD2's layouts. (#2353)
- PD2's layouts for Siege, Lava, Fortress, Caldeum, Westmarch, Demon Road and Kyovoshad. (#2353)
- Map events and room counts now work on maps m06-m25, not only m01-m05. (#2356)
- Lay the groundwork for PD2's own map system, which stays off while Cartographer is installed. (#2359)
- Without Cartographer, a PD2 map opens a red portal to its own level from Harrogath. (#2360)
- Native PD2 maps apply their monster and player stats, and saved Cartographer map stats. (#2361)
- Map events roll on PD2's tiered maps; Horazon drops by tier and opens a portal to a map of his tier. (#2362)
- Native maps apply their area stats, swap in their bosses and roll their map drops. (#2363)
- Unique map bosses open their portals and drop their loot again, starting with Zhar's Sanctum. (#2364)
- Cartographer maps m01-m25 open their original PD2 maps without Cartographer. (#2365)
- The Cartographer plugin no longer ships: every map and uber fight runs on the mod's own code. (#2367)
- The Rathma, Lucion, Diablo Clone and Bitter Depths fights now use their original PD2 maps. (#2369)
- Restore PD2's 12 map level types and their automap, so 16 more PD2 maps can open natively. (#2370)
- Restore 53 of PD2's map and event levels, their warps and strings as unreachable data. (#2372)
- Add items m26-m40 for the rest of PD2's original maps, and pair m01-m25 with their PD2 maps and tiers. (#2373)
- Put PD2's map properties, affix mods and unique-map mods back on the native map stats. (#2374)
- Add PD2's map cube recipes for the original maps (some wait on later map work). (#2375)
- Maps now drop from PD2's tier pools, over the original maps that open natively. (#2376)
- Remove the retired Cartographer data: its map files, bosses, monsters and map properties. (#2377)
- Move the native maps' player-tick signature into the toolkit. (#2381)
- The Maps stash tab and map bosses follow each map's PD2 tier, with new tiers IV and V. (#2383)
- Give every original map item its PD2 tier type so PD2's map recipes match it. (#2393)
- Light 2.5D levels with no stock main light, like the Ruined Cistern, by their own brightness. (#2397)
- The Ruined Cistern map now ships in 2.5D at 4x, lit, with its minimap. (#2400)
- A map level's density and extra packs no longer stack if the level opens twice in one game. (#2414)
- The 2.5D Ruined Cistern now has its boss, monsters, chests, shrines and entrances again. (#2416)
- The 2.5D Ruined Cistern's floor and wall art now ships in the release package. (#2418)
- Native Tomb Event, Poisoned Well, Dark Temple and Descent maps spawn their own PD2 bosses. (#2421)
- The Catalyst Shard map recipe forces a map event again on the native maps. (#2425)
- Redraw 4x outdoor floor tiles that showed seams or spilled alpha. (#2430)
- Place the seal portals and tomes in Zhar's Sanctum and its three wings. (#2431)
- The 2.5D maps use their own pd2r25d file names. (#2432)
- Act 4 lava floors in the River of Flame and Demon Road 2.5D maps no longer show a bright edge. (#2435)
- Split oversized 4x outdoor floor textures so Desert and Jungle maps load. (#2438)
- 2.5D map variants that share tiles reuse their 4x upscale, so the maps build faster. (#2440)
- Caldeum 2.5D maps build again: walls whose tile has no visible pixel are skipped. (#2452)
- Lucion's death portal now opens the original PD2 Temple of the Triune. (#2456)
- Place the chests and the Sacrifice Altar again in the Temple of the Triune.
- Draw automap lines for the PD2 tiles added to existing native map level types. (#2458)
- The 2.5D map install rebuilds only new or changed maps. (#2459)
- The 2.5D map install builds maps in parallel and caches each build step. (#2463)
- Place the Outer Void's three red portals again. (#2477)
- Show the Outer Void's water ripples, rocks and bubbles around its three bosses. (#2479)
- The 2.5D Siege Map splits its oversized cliff wall texture so D2R can load it.
- Kanemith Outside (Dakenshar) gets its 2.5D biome, preset, vis and model LOD entries in git.
- Installing a test build with unchanged 2.5D maps now takes seconds instead of many minutes. (#2489)
- Act V maps spawn their own bosses, the Siege Map boss among them.
- A fully cached 2.5D map install no longer starts Real-ESRGAN for its device check. (#2492)
- 2.5D maps that share a tile set no longer draw walls from another map's art (Diablo Clone arena).
- A fully cached 2.5D map install with a new build key takes about 2.5 minutes, not 8. (#2500)

#### Fixes

- Map stat lines now show without Cartographer, using the mod's own text. (#2388)
- The hook-owner test now also checks hooks installed by signature. (#2389)

#### Improvements

- Launcher updates download only the changed parts of the mod, not the whole 1.3 GB package. (#2427)
- Every merged 2.5D map is built in one consolidated pass.
- Pin the toolkit to the PlayerTick signature commit. (#2504)

### 0.2.8-alpha (2026-11-28)


#### Features

- A Holy Sword parry now plays its parry sound. (#1485)

#### Fixes

- Rathma's fire spire waits until Rathma loses 10% life and vanishes below 16%, as in PD2. (#1872)
- Maps got new sizes and monster density, and Horazon's Memory now spawns PD2's Arcane monsters (#2125).
- Render the Invader portal black in HD. (#2193)
- Treasure Fallen now flees, wanders and Blinks like PD2 (#2218).
- Make Slow Missiles skip prime evils, as in PD2 (#2219).
- Block Cloak of Shadows in the Dclone, Rathma, and Lucion encounters. (#2220)
- Make Taunt affect all eligible monsters within its radius, as in PD2 (#2221).
- Twister and Tornado now shorten Gust's running cooldown on each cast.
- Fix Power Strike variants' attack rating bonus and excess physical damage (#2224).
- Fix lightning and missile thorns, including physical thorns' open wounds rolls (#2226).
- Fixed Holy Bolt, Fist of the Heavens and Holy Nova healing allies by the wrong amount (#2227).
- Make Sorceress Hydra fireballs pass through monsters, exploding on each hit, as in PD2 (#2228).
- Void knights fire their own element's missile, as in PD2 (#2231).
- Esc > Loot Filter shows D2R's own screen, with no dead Pyre rows, when the settings host is off (#2243).
- Pyre no longer logs a refused status row at startup (#2244).
- Fixed buying the same map orb repeatedly from Anya (#2248).
- Remove stray color markers from gold map-orb names in shop confirmations. (#2249)
- Rotting Horror, Nakrul, Iskatu, the Warlord of Blood and the Writhing Deceiver can be targeted again (#2250).
- The Loot Filter Profile dropdown now lists your own filters from the filter folder.
- Fix a stats pool assert on Save & Exit caused by gem and rune stat lists. (#2279)
- Added a visual roadmap and simplified player guides in the README. (#2280)
- Invader Barbarians and Paladins no longer T-pose while whirlwinding or charging (#2284).
- Startup log now names every failed engine rule; new `core-rules installs` lists each one. (#2286)
- Fix Token of Absolution use to refund skill and stat points (#2294).
- Every Invader class now plays its death animation and leaves a body. (#2301)

#### Changes

- Sunder charms no longer drop. (#2299)
- Stop Heralds from spawning in Terror Zones. (#2302)
- Update Cartographer to 0.1.3, fixing failed portal item loss and stale automap walls (#2313).

### 0.2.7-alpha (2026-11-25)

- Split the skill functions source into one file per rule (no behaviour change).
- Fixed Cast Triggers (skill on cast and on block) not starting on D2R 3.4 (#2112).
- Send map and bossing items to their stash tab with Ctrl+click from any tab (#2115).
- Remove the Holy Freeze mercenary from Greiz's hire list (#2117).
- Raise the stash gold cap to 25,000,000; all shared stash pages share one pool, as in PD2 (#2118).
- Fixed Shift+Click with an Almanac to identify all inventory and Cube items (#2123).
- Show the Horadric Navigator and Almanac in the skill picker (#2124).
- Stop Leap Attack and Blade Shield from wearing out weapons (#2155).
- The Act 1 mercenary's Strafe restarts her bow draw for each extra arrow (#2156).
- Give the Act 2 Might mercenary Thorns at PD2 skill levels instead (#2157).
- Run mercenaries and pets back to you when they fall behind, as in PD2 (#2158).
- Fix stray color markers in the names of Anya's map orbs (#2160).
- Restore gold names for Anya's map orbs without stray color markers (#2163).
- Play the item's sound when Ctrl+click sends a map or bossing item to its stash tab (#2172).
- Fix map orbs bought from Anya failing with "That item has just been traded" (#2173).
- Fixed map Bosses not spawning since the Bind and Summon plugin was bundled.
- Ctrl+click or Shift+right-click on a big stack in the Maps or Bossing tab now moves 50 to the inventory.
- Shift+right click on a Gems, Materials or Runes tab item now takes it out to the inventory.
- The inventory lock now locks only charms in the charm rows; other items there stay movable.
- Gems, Materials and Runes stash tabs now reach 255 on installs that kept an old config.
- Ctrl+click or Shift+right-click on a Gems, Materials or Runes stack now takes up to 50.
- A TCP/IP client's quick-move of a big Maps or Bossing stack now leaves 50 in its inventory.
- Ships Cartographer 0.1.2. (#2196)
- Melee attacks reach as far as in PD2 again (the reach rule was switched off).
- Sacrifice now reaches one step farther, as in Project Diablo 2.
- Ship the loot filter strictness levels, with Starter active by default (#2234).
- Pick the Item Roll Ranges and Controller QOL options in Options > Gameplay (#2237).
- The old single `filter.json` no longer ships, so each loot filter lists once (#2239).
- Esc > Loot Filter now holds Pyre Loot Filter's profile and toggles, in place of D2R's own filters.
- Add the Semi strict and Ultra strict loot filters and retune all levels, Resurrected theme (#2245).

### 0.2.6-alpha (2026-11-23)


#### Features

- Maps and Bossing tabs, and Maps tier and base buttons, glow when a quick-moved item lands there (#2116).

#### Items

- Socketing a stacked gem or rune now uses one and keeps the rest on the cursor (#2119).

#### Fixes

- Fixed the DPS Counter not showing above the life globe (#2144).

### 0.2.5-alpha (2026-11-23)


#### Items

- Raised the Gems, Materials and Runes stash tabs to stacks of up to 255 (#1767).
- Let throwing weapons, javelins and quivers drop with sockets, as in PD2 (#1828).
- Added PD2's rare chance for an imbued Phase Blade to become the Armageddon Blade (#1843).
- Stopped Embersworn from dropping from the unique roll, matching PD2 (#1852).
- Gheed in a map event has a 1 in 200 chance to sell Kadala's Heirloom (#1915).
- A stackable bought from a vendor now joins a held stack of the same item, as in PD2 (#1916).
- Uniques bought from the map event Gheed now arrive identified (#1962).
- Charged skills with no charges left stay on the skill list and keep their hotkey, as in PD2 (#1992)
- Slow on items no longer slows the prime evils and other bosses PD2 protects, as in PD2 (#2004).
- Vendors now refuse what PD2 vendors refuse: gems, runes, most stackable items and Uber maps (#2012).
- A quest drop stops for everyone once the quest is done in the game, as in PD2 (#2023).
- You can carry up to 5,000,000 gold at any level, as in PD2 (#2027).
- The Skeleton Key Unlimited opens locked chests and doors without using up a key (#2030).
- A corrupted item's tooltip shows the stats its corruption added or changed in red (#2070).
- A map sent to a full Maps tab now stays in your inventory instead of vanishing into hidden storage (#2095).
- A map put into the stash now tops up the stack of the same map first (#2096).

#### Bug Fixes

- Tidy no longer leaves a key stack over 50 in your inventory (#1785).
- Fix Leap and Leap Attack crossing the screen at run speed instead of PD2's leap speed (#1788)
- Fixed Valkyries turning back from far monsters instead of attacking them, as in PD2 (#1790).
- Gave Shadow Warriors PD2's AI: they mirror the owner's buffs and chase targets farther (#1800).
- Fixed the Decoy not getting its PD2 summon skills (Strafe, Critical Strike, Pierce, Penetrate) (#1801).
- Poison Creeper hits poisoned foes, and vines eat corpses at full life or mana, as in PD2 (#1802).
- Made mercenaries keep Battle Orders up, whirl and curse as in PD2 (#1803).
- Restore the Maps and Bossing stash tabs when the mod's d2rloader.toml lost add_shared_tabs (#1808).
- Jewel Fragments now have a cell in the Materials stash tab and stack there (#1811).
- Fixed Whirlwind and Blade Dance hits not triggering melee splash (#1812).
- A stack put on a partly full Gems, Materials or Runes tab cell tops it up to the limit and keeps the rest (#1816).
- Fixed Ctrl+click stack split on a Shared stash tab putting the whole stack down (#1820).
- Fixed Ctrl+right drop and Ctrl+Shift+right cube hotkeys doing nothing on items in the Cube grid (#1821).
- Fixed Classic and Lord of Destruction characters failing to save after a level-up or gear change while hurt (#1825).
- Fixed the Gems, Materials and Runes tab tooltip showing a stale quantity instead of the cell count (#1827).
- Made magic items always roll a prefix and a suffix from item level 65 (85 jewelry, 90 charms) (#1829)
- Fixed Frenzy stacking to the skill level instead of reaching its full bonus at 5 hits (#1831).
- Stop Telekinesis from picking up arrows and bolts, as in PD2 (#1833)
- Keep Dim Vision and Terror at full length in Nightmare and Hell, as in PD2 (#1837).
- Stop a hit that blinds from replacing the target's curse, as in PD2 (#1837).
- Raise the missile pierce cap from 4 to 10, and 6 for Lightning Fury, as in PD2 (#1839).
- Made Poison and Exploding shrines drop PD2's gas and fire throwing potions (#1851).
- Fixed the Maps and Bossing stash tabs missing pages on Classic and LoD characters (#1854).
- Talic's Whirlwind and Korlic's Leap now play their HD animations (#1858).
- Make chill also lower faster cast rate (not below 0) and Leap speed, as in PD2 (#1861).
- Fix Dragon Talon's kick damage to use its synergies and drop the last kick's knockback, as in PD2 (#1862).
- Fix Half Freeze Duration: 2 or more points now prevent freeze and chill, as in PD2 (#1864).
- Fixed Mind Blast not stunning at 1 hard point and capped Smite's stun on players, as in PD2 (#1865).
- Make dual wielders attack at the faster weapon's speed instead of the average, as in PD2 (#1867).
- Fixed Blade Sentinel missing PD2's periodic area hit with the caster's weapon damage (#1869).
- Made Frozen Armor and Enchant also buff allies in range, at half strength for other players and mercs (#1870).
- Fixed Lieutenant of Sin never casting Blaze and Armageddon on their cooldowns, as in PD2 (#1871).
- Unsummoning your Iron Golem now drops the item it was made from, as in PD2 (#1873).
- Magic quivers now roll a prefix and suffix at item level 65+ (#1882).
- Fixed a very fast pick-up and Ctrl+put-down of a stack sometimes not splitting on a merge (#1885).
- Fixed skills on striking not casting during Whirlwind and Blade Dance (#1889).
- Fixed Berserk's pierce and phys res penalty stuck at 5%; all its effects now match its tooltip (#1900).
- Bosses' Amplify Damage curse now obeys curse resistance and max curses (#1902).
- Frenzy gains a charge on every swing, hit or miss, as in PD2 (#1904).
- Fixed a skill description index assert from two skills naming a missing skill description (#1908).
- Cursed bosses now cast Amplify Damage on you, as in PD2 (#1918).
- A unique quiver (or any item) in the map Gheed's stock can be bought only once (#1923).
- Fixed joined TCP/IP players being unable to buy the map event Gheed's uniques (#1924).
- Made aura mercenaries turn their aura back on when they lose it, as in PD2 (#1925).
- Made Battle Orders mercenaries also buff party members and your other summons, as in PD2 (#1925).
- Fixed Fend, Zeal and Fury hits not widening their splash with each hit as in PD2 (#1936).
- Fixed act 4 and 5 mercenaries missing hireling rules for ally buffs and Static Field (#1937).
- Fixed Mind Blast: consecutive casts widen it, and it no longer converts monsters (#1946).
- Fixed a stunned player getting a longer stun from another player's or a pet's hit (#1947).
- Ormus' ring for returning the Gidbinn is corrupted, as in PD2 (#1950).
- Fix Leap and Leap Attack bouncing the Barbarian on landing (#1961)
- The Amazon's Decoy now plays its Strafe animation in HD (#1964).
- Combat Reflexes' tooltip shows its flat life bonus instead of a percent (#1965).
- Mercenaries and summons follow you, and warp back when far, as in PD2 (#1989).
- Iron Wolves take maces, scepters, wands, orbs and Paladin shields; Barbarians axes, maces and hammers (#1990).
- Howl and War Cry now reach as far as in PD2 (#2013).
- Map, uber and Zhar portals stay linked when you walk far from them, as in PD2 (#2020).
- Monsters gain 70% more life per extra player, as in PD2 (#2025)
- Dragon Talon and Dragon Flight character screen damage shows PD2's kick damage base (#2051)
- Decoy on a controller now goes to the reticle or the nearest enemy instead of next to you, and Decoys no longer come back when you rejoin a game (#2068).
- Duriel's Smite, Jab and Charge now play their HD animations (#2083).
- Scarabs, Blunderbores, Siege Beasts, Radament and more now play HD animations for special attacks (#2092).
- Stash affinity writes its retry log lines once per item, so a full Maps tab no longer drops FPS (#2094).
- After a Ctrl+click stack split on a Shared stash tab, the rest shows on the cursor at once (#2097).
- Remove plugin log lines that only served game checks; the per-event ones cost FPS (#2101)

#### Changed

- Gave aura-enchanted bosses PD2's eight monster auras, capped at level 13 (#1830).
- Shorten the wait before you can use a portal again to 0.6 seconds instead of 3 seconds, as in PD2 (#2022).

#### Skills

- Made Valkyries and revived monsters act sooner, and large revived monsters fit through tight gaps (#1835).
- Melee attacks reach further as in PD2: monsters by 1, players by half their weapon's range and 1 more against a moving target (#1977).
- Redemption no longer eats the corpses of player summons and mercenaries, as in PD2 (#1987).
- Summoned minions act sooner after they appear, as in PD2 (#1988).
- An aura no longer changes the speed of a Charge or Lucion Dash already under way, as in PD2 (#1993).
- Sacrifice kills now make the corpse explode, damaging nearby enemies as in PD2 (#1994).
- Blood Golem heals itself and you for its listed life per hit, as in PD2 (#2001).
- Raven summons 1 raven per cast, plus 1 more per 10 hard points, as in PD2 (#2002).
- The character screen's skill Damage for Vengeance, throws, kicks, charge-ups, arrows and Blade Fury is PD2's (#2005)
- Missile and area hits leech half the life and mana, and Leap Attack a third of the life, as in PD2 (#2009).
- Changed chance to hit to PD2's formula, which can reach 100% instead of 95% (#2010).
- Whirlwind and Blade Dance now hit every 0.24 seconds, twice when dual-wielding, as in PD2 (#2015).
- Whirlwind and Blade Dance always spin through a target in reach and end just past it, as in PD2 (#2016).
- Chilling Armor's ice shard now falls on the ranged attacker, as in PD2 (#2017).
- Sacrifice's life cost is lowered by your damage reduction, as in PD2 (#2018).
- Grim Ward works on hard corpses such as skeletons too, as in PD2 (#2019).
- Inferno and Arctic Blast fire their full line again at each start while you keep channelling, as in PD2 (#2024).
- Jab, Inferno, Arctic Blast and Blade Fury animate faster, with PD2's shorter frames (#2028).
- Blessed Hammers and other missiles no longer set off Sacrifice corpse explosions (#2043).
- Split Throw's attack speed buff lasts for the whole throw and ends with it, as in PD2 (#2045).
- The character sheet's chance to hit now shows PD2's chance, up to 100% (#2048).
- Dragon Talon and Dragon Tail kicks deal PD2's base damage, from your gear, dexterity and boots (#2051)
- Hunger works on hard corpses such as skeletons too, as in PD2 (#2067).

#### Characters

- Added the max-level aura on level 99 characters (#1838).
- Running no longer drops your defense to 0: monsters must roll to hit you, as in PD2 (#2074).

#### Maps

- Stock the map event's Gheed with up to 5 random uniques and keep him standing still (#1842).

#### Changes

- Classic/LoD characters play the full mod; move SharedStashSoftCoreV2.d2i out of the save folder first (#1853).

#### Features

- Gold within a few yards of you is picked up automatically outside town, as in PD2 (#1863).

#### Monsters

- Monsters steal a sixteenth of the mana they did, and Mana Burn bosses drain far less mana (#1995).
- Werewolf and Werebear no longer block your other skills for a moment after you shift.
- Oblivion Knights and the void knights cast PD2's monster curses, not the Necromancer's (#2003).
- Baal's throne waves come 5 seconds after his taunt instead of 10, as in PD2 (#2014).
- New HD models and mercenary portraits for the Dark and Light Ascendant, by RuffnecKk.

### 0.2.4-alpha (2026-11-22)

#### Bug Fixes

- Throwing weapons, throwing potions, arrows and bolts no longer split with Ctrl+click, as in PD2 (#1789).
- The launcher now gets each release and accepts both D2R 3.3 and 3.4 builds (#1791, #1796).

### 0.2.3-alpha (2026-11-22)

#### Bug Fixes

- Stash affinity also works with the Shift+Right Click stash hotkey. (#1724)
- Maps and Bossing tabs refuse an item dropped into a cell that is not its own (#1726).
- Monsters Remaining now shows a number in outdoor zones once most of the zone is explored, and reads 50+ instead of 25+. (#1729)
- Fixed the Act 2 mercenary refusing spears and polearms (#1730).
- The Maps and Bossing stash tabs only count their page once its arrows were sent, and hide when the stash has too few pages. (#1742)
- A map currency or boss item dropped by hand onto its own stack on the Maps and Bossing tabs now stacks. (#1744)
- Map currency and boss parts sent to the stash stack onto their Maps and Bossing tab cells. (#1744)
- A wrong drop onto a Maps or Bossing cell no longer leaves an invisible item on the cursor (#1749).
- A hand drop past a full Maps or Bossing stack now tops it up to 50 and keeps the rest on the cursor. (#1758)
- After a top-up or refused drop on a Maps or Bossing stack, the item left on the cursor shows at once. (#1762)
- Refused Maps/Bossing drops stay clickable, and quick-moves and late tab switches are filtered too. (#1766)
- Maps and Bossing stacks top up to 255, and a stack taken out shows its 50 on the cursor (#1771, #1772).
- Shift+Right Click stashes like Ctrl+click; Ctrl+click out of a stash tab tops up stacks (#1773, #1774, #1775).
- Fixed the Act 1 mercenary refusing crossbows and quivers (#1779).

#### Items

- The stash Materials tab has cells for Worldstone Shards and craft infusions (#1725).
- The stash Materials tab has cells for Puzzleboxes and Puzzlepieces (#1750).
- Paired each ready orb with its plain orb on the Maps tab and removed the Bossing key cells (#1776).
- Vendors no longer buy runes. (#1777)

#### Improvements

- Lock Inventory also locks the charm rows, inventory rows 5-8 (#1727).
- Maps and Bossing tabs show a red cell and keep the item on the cursor over a wrong cell (#1745).
- Maps moved by Ctrl+Click or Shift+Right Click stack onto a same-map stack first (#1759).
- Maps and Bossing tab stacks hold 255; taking one out gives 50 (#1763).

#### Mercenaries

- Removed the Holy Freeze Act 2 mercenary from Greiz's hire list (#1728).

#### Features

- Add a loot filter builder made from PD2R's item data, and a ready Regular filter. (#1769)

### 0.2.2-alpha (2026-11-21)

- Invaders now wear their real player-class art in legacy and HD, and drop the weapon they carry. (#1215)

#### Features

- Controller: LB + RB + A sends a whole stash or stack-tab stack to the Cube.
- Pad: RB + A on a stack-tab stack moves 5 to the inventory, LB + RB + A sends it to the Cube (#1515).
- Corrupted Annihilus and other dyed items now show a red-tinted picture in the inventory. (#1529)
- The zone info now shows Monsters remaining: N (N+ until every room is visited). (#1534)
- Bind and Summon plugin included: summons and Bind Demon return after a rejoin, and skeletons rise without a corpse (#1535).
- Map tooltips list the immunities their monsters have, like "Immunities: C120, F120" (#1552).
- An unidentified map gives +30% Item Quantity: kills roll the monster's drops again more often (#1596).
- Mercenaries wear an amulet, two rings, gloves, a belt and boots, and gain their stats (#1627).
- The mercenary panel lays out its gear like the inventory, HD and legacy, in a taller panel (#1651).
- The controller mercenary panel lays out its gear like the controller inventory, in a taller panel (#1657).
- Controller: the Lock Inventory padlock shows at the inventory grid's bottom right and works with the pad.
- Controller: on the Maps stash tab, LB/RB pick the base and the left stick click the tier (#1669).
- The Lock Inventory padlock is larger, just under an inventory cell, in HD and legacy.
- Controller: the stash Maps tab shows a legend for LB/RB (base) and the left stick click (tier).
- Controller: a "LB + A Split Stack" legend shows in the inventory while a stack is held.

#### Fixes

- Show a Sacrifice tooltip when hovering over the altar button (#1530).
- Fixed the All Attributes bonus text on item tooltips (#1531).
- Restored the Palace Cellar Level 1 waypoint name.
- Fix dropped Worldstone Shards to look like crystals in HD. (#1533)
- Stacks of gems, runes and other materials keep their full count in the Gems, Materials and Runes stash tabs (#1537).
- Restored the Cairn Stone order on the deciphered Scroll of Inifuss (#1538).
- Throwing weapon stacks and gamble prices now cost what they do in PD2 (#1539).
- Fix starting equipment and inventory sizing for new Classic and Expansion characters (#1543).
- Act 1, 2 and 5 mercenaries no longer crash the game when you change area after they die.
- Restored the original D2R inventory settings for mercenaries and the Ancients.
- Fixed the display of Zinthros's name for the Act 3 mercenary (#1571).
- The Horadric Navigator and Almanac can be put on the skill bar like the Tome of Town Portal (#1591).
- Larzuk's Puzzlebox, Puzzlepiece and five other rare items now drop from monsters (#1600).
- Map events show their cross on the minimap again (#1601).
- Big fights no longer stutter from log writes on every hit, like Multiple Shot's arrows; those lines now need PD2R_HOT_LOGS (#1609).
- Superior items no longer count their stats in vendor prices, and repair costs cap at 250000, as in PD2 (#1625).
- Healers (Akara, Drognan, Fara, Ormus, Jamella, Malah) cure poison again.
- Monsters Remaining is a zone info row (hides with TAB, not in towns); 25+ above 25 or under 90% explored.
- Controller: the stash's Maps and Bossing tabs and page stop work with a rebound LT/RT, pads 2-4, DS4 and Steam Input.
- Controller: the stash Personal tab reads "Personal" in full.
- Hide the Pyre Stash Search box in the controller stash (#1684).
- Controller stash: Maps and Bossing use the Mats tab frame, with no extra borders or shift.
- Inventory hotkeys: drop and Cube move work with any panel open, Identify uses any ID item, all play sounds (#1698).
- The Cube grid and Transmute now work on the Maps and Bossing stash tabs; their unused cells are gone. (#1699)

#### Getting started

- See the [Linux setup guide](docs/linux.md) to play with Wine or Proton (#1541).
- Ctrl+clicking a map, uber item or map crafting item into the stash files it on its own shared stash tab. (#1553)
- The stash gets Maps and Bossing tabs: maps sort by tier and base, boss items by boss, round the cube. (#1553)
- PD2 inventory hotkeys: Ctrl/Shift+right click drop, stash, Cube; configurable. (#1567)

#### Changes

- Updated the bundled Pyre Loot Filter to 1.3.1+rev.7.
- Added +35% movement speed to Stamina Shrines (#1572).
- A padlock in the inventory locks your and your mercenary's equipment against clicks and hotkeys. (#1578)
- Fixed map portals failing to open on some D2R 3.4 setups.
- Spire of Darkness shadows can drop Keys of Terror, Hate and Destruction again. (#1582)
- Redesign six unique quivers and use base artwork for other equipment (#1584).
- Refresh miscellaneous item icons and restore the organ portal to Uber Tristram (#1585).
- Removed 40 retained PD2 map-item icons; map uniques use stock or Cartographer icons (#1587).
- Classic missile art of #1588 keeps its HD stand-in models, now checked by a test.
- Fix a stall when a map opens by writing its one-time log lines only with PD2R_HOT_LOGS=1. (#1593)
- Leoric's Passage maps spawn undead again instead of packs of cows (#1595).
- Arrows, bolts and throwing weapons never run out, as in PD2 (#1598).
- Fixed missiles stopping at invisible walls over the void in Horazon's Memory.
- Map tuning: two renames and new sizes, shapes, densities and PD2 monster lists (#1599).
- Fixed fights freezing when Cartographer logged every kill and drop.

#### Bug fixes

- Quest rewards Potion of Life, Scroll of Resistance and Book of Skill can be used again (#1643).
- The Maps stash tab shows its label, and the Shared tab no longer pages into the Maps and Bossing pages. (#1653)
- Lock Inventory shows its `Lock Inventory` hover in HD and now has the padlock in legacy graphics too. (#1659)
- Pad players get the Maps and Bossing stash tabs, and pad paging on Shared stops at page 15. (#1661)

#### Bug Fixes

- On a controller, the Lock Inventory padlock keeps focus after A, so A again unlocks it.
- Pyre Stash Search updated to 1.3.1+rev.7: controller tab flyout, item hover cards and a duplicates filter. (#1691)
- Item Roll Ranges updated to 1.3.1+rev.61: faster hover tooltips and more range breakdowns. (#1692)
- Controller inventory shows the charm-row tint on rows 5-8, as the mouse layout does. (#1701)
- Invaders now wear the gear they will drop, and roll their weapon set with PD2's odds. (#1708)
- Invaders roll their gear when they spawn and drop exactly that gear on death. (#1708)
- A closed invader portal now disappears in HD, as it does in legacy. (#1711)

### 0.2.1-alpha (2026-11-18)

#### Maps

- The uber areas, Throne, Pandemonium, Realm of Terror and Kanemith draw HD floors, and walls where D2R has a match.
- Ten more PD2-only areas draw walls and props in HD, among them Ruined Cistern, Ureh City and Black Abyss.
- Mesa, Lava and Fortress maps draw ground beside copied D2R rooms instead of black gaps.
- Demon Road, Bitter Depths and Dark Temple draw walls and props in HD.
- Dark Wanderer bosses drop 4-6 Worldstone Shards.
- Each native map has its PD2 map boss: King Leoric, The Guardian, Nathkill The Numb, The Great Worm, Shattered Soul.
- The Shadow of Mendeln drops its loot again when it fades.
- The Treasure Fallen drops its loot as it is hit and on death, ten times in all.
- The Diablo Clone arena now holds four trapped souls, N/E/S/W around him.
- The Temple of the Triune now holds six chests.
- 20 new maps, one for each Cartographer tileset, each with its own icon.
- Four Cartographer maps now carry PD2 map names: Cathedral of Light, Ancestral Trial, Torajan Jungle and Canyon of Sescheron.
- Splashing map affix rolls on maps (monsters splash on melee hits).
- Each Cartographer map now spawns monsters from the matching PD2 map area, using the map monster variants.
- Map recipes take stacked normal maps: one stack of 3 or more upgrades or merges, and the leftovers keep their Area Level.
- The five original maps now have their own icons instead of the shared scroll picture.
- Every map's icon colour now matches its tier: T1 white, T2 gold, T3 red.
- The map line "Extra Monster Groups" now names the group it adds, for example "+1 Extra Monster Group: Hell Temptresses".
- A map with Smith, Armorer, Crafter or Jeweler affixes now says which kind of bonus drop each gives, instead of identical "Chance of a Bonus Drop" lines.
- Using a stack of maps opens one map and leaves the rest of the stack.
- Ruins of Viz'jun and River of Blood get their PD2 bosses; Johnathan, Indio and Rotting Horror return.
- Maps have more monsters and uniques; six maps are now PD2 maps with their monsters and bosses.
- The invaders event is back: its portals open and corrupted invaders step out, dropping their class ears and gear.
- Siege maps (Arreat Battlefield) end in a cliff and a ravine instead of a black field at their west and east ends.
- A native Tunneling Depths Map opens a Cartographer area in Hell, with its own native properties.
- Native maps for the Crypt, Ice caves, Jungle and Snow tilesets drop beside Tunneling Depths from one shared pool.
- Wanderer, Mendeln, Treasure Fallen and Gheed events run on native maps.
- Uber keys open their areas again with Cartographer installed; unfinished uber areas refuse without using the key.
- A Catalyst Shard cubed with a native map forces its event again.
- The Void/Tomb map event opens its portal to the Bitter Depths again, a square arena built by Cartographer.
- PD2's map items, affixes, recipes and drops are removed; Cartographer's maps replace them (old map items are not converted).
- Altar of the Catalyst stays PD2's own event beside Cartographer, so its Catalyst drops differ from Cartographer's.
- `core-maps` is now `core-events` (events and the uber fights); maps are Cartographer's.
- Updating by hand: delete `mods\PD2Resurrected\d2rloader\plugins\core-maps.dll`, it is now `core-events.dll`.
- Native map items now use the codes m01 to m05 (was cmc, cmr, cmi, cmj, cms).
- Map events fire on every Cartographer map, and `core-events event <name>` forces the next one for tests.
- Lucion spawns in his arena again (the key opens it, and he and his controller appear).

#### Getting started

- Includes a DPS counter above the life globe.

#### Items

- Rare items roll an even spread of affix counts above their item level's minimum.
- Open wounds stacks up to three hits, and deep wounds adds to its damage.
- The Horadric Navigator and Horadric Almanac are no longer used up.
- Items with replenish charges (Enigma, Oath and others) regain their used charges over time.
- Throwing potions burst into their explosion and fire, gas, cold or lightning ring.
- Weapons lose durability half as often.
- Class items roll skill bonuses from the whole class tree, gated by each skill's required level.
- Monsters cleared from Chaos Sanctuary when Diablo arrives drop nothing.
- Nova item casts (on striking, charges) burst around the target, and no longer misfire.
- The Horadric Almanac identifies again on right-click, beside Cartographer, through item spell use slot 14.

#### Maps

- Jungle and Necropolis maps draw water in their streams beyond the copied D2R rooms.
- Jungle, Kurast and Necropolis maps grow tree walls on the near side of paths, closing most gaps in their borders.
- Ashen Plains and other outdoor maps grow trees on the blocked ground past their edge walls.
- Frozen Forest and other outdoor maps close more gaps in the tree lines beyond their paths.
- Fortress Map draws the walls PD2 added inside copied D2R rooms, closing most of its border gaps.
- Tree tiles no longer draw a stone wall or cliff, which hid Fortress Map's waypoint court.
- Copied D2R rooms paste only where the map's walkable floor matches theirs, so Fortress Map draws its own walls.
- Halls of Torture Map draws stock temple pillars and cages where PD2 drew its own pillars.
- PD2 areas show "Entering <area>" on arrival instead of "Missing string".
- Dungeon boss barriers show as iron gates instead of invisible walls.
- Map waypoints draw their platform, and no stray waypoints stand on plain ground.
- Westmarch's flat ground no longer draws Harrogath stair pieces.
- The Sewers map no longer grows Kurast's jungle trees and vines on its floor.

#### Uber bosses

- Dclone's trapped-soul boulders hurt only through the fire they leave, not on impact.
- Uber fight monsters are tier-scaled again with Cartographer loaded.
- Desecration works again in the new Temple of the Triune after a Lucion kill.
- Diablo Clone fights in a desert arena of his own.
- Lucion fights in a Kurast arena of his own.
- Dclone's summon waves spawn around his arena's centre and come at you.
- Open wounds on one of Rathma's clones now splits to the other clone, like PD2.
- Rathma's key opens his three stages again, in new square arenas.
- Lucion's key opens a new square arena, and his Temple has its chests and altar again.
- Uber ingredients drop again from Hell Mephisto, Diablo and Baal (also in Desecrated) and from map bosses (map bosses about 1 in 9 with one player).

#### Fixes

- PD2 misc items (maps, stacks, essences) no longer show a potion on the ground.
- Lucion now shows his nameplate when hovered.
- Rune and gem stacks show their own rune or gem on the ground, not El or a chipped gem.
- Installing into a test slot keeps `cartographer.dll` instead of moving it away.
- Rathma's arena rooms spawn none of their own monsters again next to Cartographer.
- Characters saved on the earlier alpha load again with no "Character environment mismatch".
- Fixed a crash entering the Cow Level and other levels, in the uber monster scaling.
- Multiple Shot's missile damage bonus is back, and Demon Machine's proc arrows trigger nothing.
- The Sacrifice Altar shows in HD.
- Rathma's bone form, the Demon Pillar, Zhar and Lucion show in legacy view and can be hovered.
- The Diablo Clone, Lucion and Temple arenas no longer hold stray Act IV monsters.
- Dire Wolf, Fire Golem and other summons and bosses now cast their intended hit and death skills.
- Shrines work as in Project Diablo 2: a gem shrine upgrades one gem off a stack, nearby players share boost shrines, and resist shrines add +10 to the max resist.
- Shadow of Mendeln's wave champions and uniques now spawn as champions and uniques.
- Telekinesis, Confuse, Blessed Hammer and the monster hydras work again.
- Berserk and Blade Dance now play their body motion in HD.
- Treasure Fallen no longer mixes up its drop count with an earlier game when it dies right away.
- Cast Triggers (skill on cast and on block) now starts on every launch (#1180).
- Our plugins now load from the mod folder; updating moves the old game-wide copies out (#1180).
- Runes inside runewords show their names instead of Missing String.
- The Sacrifice Altar opens a panel: place a corrupted amulet and confirm to Desecrate it.
- Using the Sacrifice Altar after Lucion's death now runs Desecration on the amulet in the cube.
- Rathma's stage portals to the next level now open where they can be reached, not behind a pillar.
- Entering an arena shows its own name instead of Missing String.
- No more random shrines, wells, chests or barrels in the arenas.
- Invaders are visible and animate in both graphics modes.
- The Invader portal shows as a red portal in HD.
- Dclone now plays his run animation in HD.
- Lucion now plays cast and run animations in HD.
- Lucion no longer rises off screen when he dashes.
- Both of Rathma's clones now spawn in the last stage.
- The Sacrifice Altar no longer risks a crash with no game.
- Lucion's dash no longer misbehaves after an earlier dash was cut short.
- tools/install.ps1 refuses a test slot the run has not locked.
- Dark Pact's damage synergies from curses work again.
- Arriving in the Diablo Clone, Lucion and Rathma arenas no longer puts you on top of the boss.
- Diablo Clone's fire nova now draws as a fire nova in HD.
- Rathma's first stage no longer opens a portal until the boss dies.
- Diablo Clone's soul pillars can be targeted and block missiles.
- Diablo Clone's soul pillars can no longer be killed.
- The map tooltip shows Tier 1, 2 or 3 correctly on every class.
- A new map dropped onto a stack of maps you saved earlier now merges with it (#1340).
- Corrupted, Area Level, density, magic find and experience list first; Corrupted no longer recolours lines after it.
- The map info panel no longer lists the Corrupted and Corruptor marks under "Players have".
- Desecration and the corruption roll write the right properties, not a map stat.
- The Sacrifice Altar panel shows one blank slot and a bigger close button.
- The Sacrifice Altar can be used once per game, as in PD2.
- Charms in inventory rows 1-4 are tinted red, like PD2.
- Two same-name unique charms in the lower charm rows now both show red, as they give no stats.
- Legacy: the "of the Adventurer" map affix now has its name, and the Fortified, Imbued, Scouring and Upgrade-map orb descriptions match the HD text.
- The Large map prefix now shows its name in legacy graphics.
- Magic item prefixes and suffixes that showed no name in legacy graphics now show it.
- Monsters in Horazon's Memory and other native maps now draw in HD.
- Orb of Fortification works on a normal map or a stack of normal maps, and leaves the rest of the stack.
- Maps no longer drop as magic from monsters.
- A map boss now drops the loot of the map's tier (T1, T2 or T3), not one fixed tier per boss.
- The Sacrifice Altar can be opened and closed with a controller from the START menu.
- With a controller, the Sacrifice Altar panel now takes the D-pad and closes with B.
- Holy Sword with a two-handed sword now parries attacks like it does in Project Diablo 2.
- Mass Identify and Item Durability are no longer bundled.
- The Potion Counter now shows each belt potion picture above its belt slot on the controller HUD.
- Ethereal items now keep their full maximum durability instead of half.
- The Sacrifice Altar panel opens only from the altar in the Temple. The controller inventory tab bar no longer shows an altar tab.
- Assassin claws now block while walking and running, as in Project Diablo 2.
- Throwing weapons keep their stack when their durability runs out, and repair to full.
- Dodge and avoid now roll while walking and running, after a failed evade, as in Project Diablo 2.
- The Horadric Cube in the stash's Gems, Materials and Runes tabs shows its full 4x4 grid.
- A map split off a stack stacks again right away, without a new game.
- Mercenary skills with no icon (Vigor, Meditation, Meteor, Blizzard, Whirlwind, Strafe and more) now show HD icons.
- A map used from a stack opens at its real Area Level, not double.
- Cast Triggers now loads alongside Controller QoL (QoL's cast observer is off).
- The Ascendant mercenary shows its own legacy sprites and a Zakarum Council HD model.
- Skill-on-cast and skill-on-block procs (Ormus' Robes, Dragonscale) work again.
- Socketed gems and runes no longer apply their bonuses twice.
- Bone Spear, Teeth and other multi-missile skills no longer hit monsters off the visible missiles.
- Move Only keeps its own icon on the skill button instead of another skill's.
- Frozen Orb plays its cast animation again.
- Hydra and Lesser Hydra last their full duration again.
- The Warlock can now use Move Only like the other classes.
- The Scroll of Inifuss can be right-clicked and read again.
- The gate no longer leaves a skipped `table-diff` check on a PR when a label is added or the PR closes (#897)
- The Altar guardian's death is now heard on native maps, so its clones clear and the shards unlock.
- Map events (Spire, Gheed, Mendeln and the rest) now finish on native maps.
- The Almanac identifies Cube items; use it from the inventory, since D2R can't use items in the Cube.
- Restore PD2 item names ("an evil force") on the Cartographer build.

#### Features

- The Dark Wanderer map event spawns a buffed boss a few seconds after the Wanderer dies.
- Horazon's death opens a red portal to a second map at the source map's level.
Local install now includes Cartographer and the companion plugins.
- The download now includes the license and notice files.
- Maps now come in Tier 1, 2 and 3 (area level 87-89) and never roll magic.
- Rare maps roll 27 of PD2's map affixes (9 prefixes, 18 suffixes) in their tier bands: monster life, damage and speed, player stats, density and exp.
- Rare maps now roll many more of the map modifiers: monster elemental damage, attack and defence modifiers, extra monster groups and an extra boss, more monster rarity, and bonus item drops (weapons, armor, crafting items, jewelry). Only the Splashing modifier is still missing.
- Fortified maps now also give +100% chance for monsters to drop extra items.
- Corrupting a map can now also give deadly strike, cannot-be-frozen, more monster rarity, or bonus jewelry drops.
- Anya in Hell also gives you 3 random Tier 1 maps (item level 99) with her reward.
- Normal maps with the same stats now stack up to 50; rare maps and maps with a different Area Level or event do not.
- Cube a rare map with a class invader ear: +50% chance for monsters to drop extra items, that class's ear drops, and two class modifiers (some weaken the player). One ear per map (#1347).
- The charm area (inventory rows 5-8) has a slight tint in HD.
- Controller QOL Updates (PyreFly) now comes with the mod, for smoother controller play.
- After a block, parry, dodge or evade a player cannot avoid again for 4 frames, as in PD2.
- Zhar, Leoric, Na-Krul and the Butcher use PD2's own voice and combat sounds.

#### Changes

- The uber arenas are now small enclosed rooms; Diablo Clone fights in a swamp.
- The legacy inventory now shows PD2's whole panel: helm slot, I/II tabs, 8 rows, gold and close strip.
- The legacy inventory's equipment slots and grid now sit exactly inside the frames PD2's art draws.
- You can carry a second unique charm of the same name; two of them in inventory rows 5-8 both give no stats until one is moved out.
- The HD inventory's 10x8 grid now has full-size cells and fills the panel width.
Cartographer maps get PD2's map cube recipes, and the Cartographer's and Fortify orbs are back.
- Maps drop in Hell as a T1 pool; map drop tables are PD2's.
- Diablo Clone's nova-phase missiles show in HD again.
- Dclone's ring of fire draws its tall flame pillars in HD, and his fire wall uses Diablo's HD flames.
The Sacrifice Altar panel uses the inventory's amulet slot art, drops its inner X button and centers its contents.
Cubing a unique, rare or crafted quiver with PD2's tier recipe upgrades it and keeps its affixes.
Unique, rare and crafted quivers can now be upgraded to their next tier in the cube.
- With a controller, all 8 rows of the inventory can now be seen and used.
- With a controller, hold LB (or your Controller QoL modifier) and press A to put down one item of a held stack.
Includes a Potion Counter that shows PD2-style potion pictures above the belt.
- Runs on D2R 3.4 (build 95032) as well as 3.3 (#1509).
- Charms work only in inventory rows 5-8, as in PD2. The launcher removes the old Charm Inventory plugin; a hand install must delete d2rl-charm-inv.dll and .mpq.
- The inventory is now 10x8 as in PD2, and the Charm Inventory is gone: empty it into your inventory or stash before updating.
- The Uber Tristram key opens D2R's Tristram arena, fought with PD2's primes, minions and drops.
- Horazon drops six native maps and opens no portal for now (#959, portal in #1028).

#### Tools

- install.ps1 -Data installs into a test slot again, through the toolkit's slot_install.py.
- pd2_merge waits for one of 4 machine-wide slots (PD2R_MERGE_SLOTS) to cap RAM use.
- Add an orchestrator skill and a game-check recipe doc for agents.
- `tools/worktree_remove.ps1` removes a worktree without deleting through its cache junctions.
- A merge rule's cache key now covers only the d2rAI-toolkit modules it imports, so a toolkit commit rebuilds fewer rules.
- Add screenshot rules to the game-check recipe.
- Orchestrator skill: stop finished workers; workers do not wait on CI.
- The CI gate replays unchanged merge rules from the shared rule cache; PRs keep only in a per-PR scratch folder.
- Two merges that miss one rule key run it once; the second waits and replays (single-flight).
- The gate skips docs-only changes and cancels the run of a merged or closed PR.
- Merge slots: the last PD2R_CI_RESERVED (2) are the CI gate's; agent merges can't take them.
- plugin\build.ps1 initialises an empty PluginSDK submodule itself in a fresh worktree.
- Gate: fork PRs fail table-diff, and label events rerun only the open PR's current head.
- CI cancels a superseded push-to-main gate run, so only the newest main commit gates.

#### Docs

- One gate rule in AGENTS.md; agent worktree and merge safety notes; stale doc facts fixed.
- Orchestrator merges without `--delete-branch`, which removed worktrees through the `pd2-data` junction.

#### Fixed

- Diablo Clone's key opens his arena again, a square arena built by Cartographer.

#### Changed

- The build drops PD2's converted level files and HD presets; Dclone, Rathma, Lucion, the Temple and Bitter Depths stay refused.
- CI gate drops the HD preset checks and artifacts, now covered by Cartographer.

#### Notes

- Alpha: characters saved with PD2's old maps may lose map items; start fresh characters for this build.
- Multiplayer is not verified with Cartographer maps and the new events plugin; test in single player.

#### Removed

- PD2's old map items, map affixes, map recipes and map-opening code are gone; Cartographer maps replace them.

### 0.2.0-alpha (2026-11-08)

#### Items

- Rare-only affixes (Visceral, +2 class skill helms, +3 skill trees) no longer roll on magic or crafted items.
- Larzuk's Malus shows a malus in HD, not an elixir.
- Crossbows and claws use PD2's attack speeds and breakpoints.
- Crushing blow rolls on normal hits.
- Purgatory gains damage per worn ethereal item, updated as they are put on or taken off.
- Spear and two-hand masteries boost crits and crushing blow; Smite's crushing blow hits harder.
- Ethereal items get +25% defense or damage, not +50%.
- Ethereal durability, rare affixes, mercenary gear drops, Tome of Identify and skill on cast/block follow PD2.
- A unique charm sold by mistake can be bought back.
- Quivers roll automagic again: arrows +2/10/18 max damage, bolts -2/4/6% enemy physical resistance.
- The Horadric Cube has a 4x4 grid.
- Stacks show their quantity on the picture (tomes excepted).
- Ctrl+left-clicking a held stack onto a matching stack adds one item.
- Curses follow duration resistance (75 cap on players), land on attracted units and fail when fully resisted.
- of Anima rolls on amulets, cold prefixes tint items dark blue, and potion texts are fixed.
- D2R's organ portal is off: the three organs make the Pandemonium Talisman.

#### Skills

- Dark Pact consumes a curse and explodes for magic damage that grows with the curses.

#### Uber bosses

- The Diablo Clone, Rathma and Lucion keys open their areas at the Blood Fountain (Hell, level 80+).
- The Pandemonium Talisman opens Uber Tristram at the Blood Fountain.
- Cubing the three Pandemonium keys in Hell opens a mini-uber portal again.
- Lilith, Uber Duriel and Uber Izual drop the organs again.
- Uber areas have no waypoint, and their monsters scale with the key's tier.
- A tier-0 key leaves three grey portals for one re-entry each, healing the boss 20%.
- Uber bosses left alone go idle and immune.
- Uber Mephisto, Diablo and Baal summon their minions; Conviction and Lower Resist work.
- Uber Tristram's last prime drops the Hellfire Torch and Black Soulstone and opens a town portal.
- Diablo Clone fights in phases: nova rounds at the arena centre, skeleton waves, immune while his adds live.
- Diablo Clone's trapped souls rain meteors and boulders by tier and die with him.
- Diablo Clone drops Annihilus, and at tiers 1-2 has a 1 in 200 chance at a Dclone unique.
- Mendeln and Rathma spawn in their arenas, reached by ghostly portals.
- Rathma fights by script: life events, held life, immunity and retreat portals below 15%.
- Rathma summons golems, a totem and void knights; his bone spear takes a share of max life.
- Rathma's last two clones share life; the survivor casts RathmaDeath and the drops are item level 130.
- Rathma and Mendeln drop the Tainted Worldstone Shard and leave a gold portal to Harrogath.
- Lucion fights in stages: blinks, Nova, a Punish frenzy, and spawners for his adds.
- Lucion's Nova, Punish and Dash show their effects, on the client too.
- Lucion's frenzy darkens the act and plays its sounds; his immunity strips poison and Open Wounds.
- Lucion's death opens portals to the Temple and Harrogath, ends his adds and drops a Demonic Cube at tiers 1-2.
- The Temple's chests drop Lucion loot, one more item per tier.
- In the Temple, cube a corrupted amulet to try a Desecration (50%, 60% at tiers 1-2); failure bricks it.
- New monsters (Lucion, Na-Krul, Iskatu and others) finish their attacks and keep fighting.
- Cross-act portals are visible, drawn as D2R's red portal.
- Royal Fire casts its ring of fire.

#### Maps

- Map events spawn in tiered maps: Altar of the Catalyst, Spire of Darkness, Void/Tomb, Gheed, Horazon, Shadow of Mendeln, Dark Wanderer, Treasure Fallen.
- A map event's spawn sends its notify line in red chat.
- Killing Horazon drops maps and opens a portal to a map of the same or next tier.
- Leoric, the Siege Beast, Sharptooth, Zhar and the other map bosses spawn, run their AI and summon adds.
- Unique map bosses leave a portal onward and drop charms, facets and puzzle pieces.
- The Outer Void has three random bosses, and its portals lead deeper, then home with uber parts.
- Zhar's Sanctum has seal portals and tomes; Zhar's charms get a skill tab prefix.
- Monsters in maps can drop unique maps.
- Fortified, drop-bonus and item-drop map stats apply on kills; fortified maps no longer double key rolls.
- Duplicated maps spawn their boss twice.
- A map's area stats apply on all its levels.
- Teleport blockers stop teleports past them.
- Map tooltips show the tier, without raw format codes.
- More maps draw walls, props and tree borders in HD; trees no longer block paths or hide the character.

#### Sounds

- Zhar the Mad has his own voice.

#### Fixes

- Uber, map and skill states (immunity, Hunger, Desecrate, Vengeance) are real states, so their checks fire.
- Druid vines eat each corpse once.
- Split Throw's weapons show, split and return.
- Legacy graphics draws D2R's ground and PD2's maps in the right colours, and shows PD2's missiles again.
- The Ascendant equips staves only; its title and skill icons show.
- PD2's own items show on the ground in HD again and keep their own pictures.
- Druid and Assassin class skills on items show their number.
- Leoric's taunt no longer crashes the game.
### 0.1.0-alpha (2026-11-05)

The first alpha: every Project Diablo II (PD2) class plays as in PD2, offline single-player, with PD2's maps. The uber
bosses and the Warlock redesign come in a later alpha.

#### Getting started

- You need D2RLoader: characters use its extended save format and load only through it.
- Characters from test builds before this release don't load.
- Includes a loot filter, stash search, item roll ranges, a charm inventory, a buff bar and left-click Paladin auras.
- PD2's names and descriptions for items, skills, monsters and areas (English).

#### Items

- PD2's items, affixes, runewords, cube recipes and treasure classes.
- Corruption: cube an item with a Worldstone Shard, once per item.
- Demonic Cube rerolls a unique or set item, keeping its base, sockets, socketed items and ethereal state.
- Cube recipes count a stack as its quantity (a stack of 3 El makes Eld); unused units stay in the cube.
- PD2's combat stats: critical and deadly strike, crushing blow, open and deep wounds, life steal cap.
- Curse resistance and extra curse slots.
- Skill on cast procs for every item that has it; skill while equipped and Phasing work.
- Ormus' Robes roll a random Sorceress skill.
- The Warlock gets PD2's class item rules (Hellfire Torch, Spirit Ward, affix rates).

#### Monsters and areas

- PD2's monsters, mercenaries, areas, shrines and objects.
- Tyrael hires the Ascendant.
- Cycle of Life and Vines heal everyone nearby when they eat a corpse.
- Torajan's eggs burst in a poison nova as they hatch.
- Minions raised by boss missiles drop no loot and give no experience.

#### Skills

These now work as in PD2. Skills not listed still play like the closest D2R skill.

- **Every class:** melee splash, skills start during Inferno and Arctic Blast, hit recovery and block end on PD2's frame.
- **Amazon:** Lightning Bolt, Lightning Fury, Exploding Arrow, Multiple Shot, Power Strike (Valkyries too) and Shattering Arrow.
- **Assassin:** the charge-up skills, Dragon Flight, Psychic Hammer and Blade Fury.
- **Barbarian:** Double Throw, Split Throw, Leap, Leap Attack, Bash, Find Potion and Find Item.
- **Druid:** Arctic Blast, Firestorm, Gust, Hunger, Fire Claws, Spirit Wolf and Fenris.
- **Necromancer:** Poison Dagger, Blood Warp, Desecrate and Golem Mastery.
- **Paladin:** Charge, Holy Light, Fist of the Heavens, Vengeance, Joust, Holy Sword, Smite and Blessed Hammer.
- **Sorceress:** Fire Bolt, Ice Bolt, Blizzard, Chilling Armor, Static Field, Combustion, Teleport, Inferno and Thunder Storm.

#### Interface and graphics

- Skill trees use PD2's layout and icons.
- Skill tooltips show the right numbers, with no stray format codes.
- PD2's monsters and effects show in HD.

#### Maps

- Maps drop; open one in Harrogath in Hell (level 80+) for a red portal, one map per game.
- A map's monster, player and area stats apply.
- A map can't be cubed with a recipe PD2 forbids for it.
- Maps built on D2R's tiles draw in HD; many walls, streams and bridges are still missing.
- Map walls show on the automap.
- A map's corrupted, socketed and ethereal drop chances apply.

#### Bugfixes

- Right-clicking an Identify scroll or tome enters identify mode again.
- Wands, staves and scepters show their class skill instead of "an evil force".
- Item stat lines no longer show their value twice.
- Runes and gem stacks show their own pictures instead of an Elixir's.
- Legacy graphics no longer crash with a PD2 skill on a skill button.
