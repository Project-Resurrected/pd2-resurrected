# Deviation list: gate patterns for skills

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Physical resistance pierce is D2R's `passive_dmg_pierce` | `skills.Penetrate.passivestat2` `skills.Berserk.aurastat3` `skills.Summon Fenris.passivestat4` `skills.Blade Sentinel.passivestat2` `skills.Blade Sentinel.passivecalc2` `skills.Delirium Form.aurastat1` |
| PD2 skill columns auratgtevent, auratgteventfunc, passiveevent, passiveeventfunc | `skills.*.auratgtevent` `skills.*.auratgteventfunc` `skills.*.passiveevent` `skills.*.passiveeventfunc` |
| PD2 skill columns checkfunc, nocostinstate | `skills.*.checkfunc` `skills.*.nocostinstate` |
| PD2 skill column general | `skills.*.general` |
| Katar item stats resolve off-tree skill descriptions | `skills.proc_SplashDamage.skilldesc` `skills.Imp Fireball.skilldesc` |
| Items' Frozen Orbs on striking are drawn by the skill's own client function | `skills.Frozen Orb.ItemCltEffect` |
| Items can cast Burst of Speed | `skills.Quickness.ItemEffect` |
| Bash: the 50% knockback roll | `skills.Bash.srvdofunc` `skills.UberTalicBash.srvdofunc` |
| Force Move | `skills.Force Move.srvdofunc` `skills.Force Move.cltdofunc` `skills.Force Move.srvstfunc` `skills.Force Move.cltstfunc` |
| Find Potion, Find Item: do functions | `skills.Find Potion.srvdofunc` `skills.Find Potion.cltdofunc` `skills.Find Potion.srvstfunc` `skills.Find Potion.cltstfunc` `skills.Find Item.srvdofunc` `skills.Find Item.cltdofunc` `skills.Find Item.srvstfunc` `skills.Find Item.cltstfunc` |
| Golem start: the Iron Golem's place | `skills.Clay Golem.srvstfunc` `skills.BloodGolem.srvstfunc` `skills.FireGolem.srvstfunc` |
| Fire Claws: the hit | `skills.Fire Claws.srvstfunc` |
| Fire Claws: the weapon's damage on the character screen | `skills.Fire Claws.SrcDam` |
| Paladin aura client start | `skills.Might.cltstfunc` `skills.Prayer.cltstfunc` `skills.Resist Fire.cltstfunc` `skills.Holy Fire.cltstfunc` `skills.Thorns.cltstfunc` `skills.Defiance.cltstfunc` `skills.Resist Cold.cltstfunc` `skills.Blessed Aim.cltstfunc` `skills.Cleansing.cltstfunc` `skills.Resist Lightning.cltstfunc` `skills.Concentration.cltstfunc` `skills.Holy Freeze.cltstfunc` `skills.Vigor.cltstfunc` `skills.Sanctuary.cltstfunc` `skills.Meditation.cltstfunc` `skills.Fanaticism.cltstfunc` `skills.Conviction.cltstfunc` `skills.Redemption.cltstfunc` `skills.Salvation.cltstfunc` `skills.Holy Fire Fire Golem.cltstfunc` `skills.Holy Freeze Korlic.cltstfunc` `skills.Holy Fire Sanctuaryboss.cltstfunc` `skills.Energy Shield SelfAura.cltstfunc` `skills.Chilling Armor SelfAura.cltstfunc` |
| Paladin aura client do | `skills.Might.cltdofunc` `skills.Prayer.cltdofunc` `skills.Resist Fire.cltdofunc` `skills.Holy Fire.cltdofunc` `skills.Thorns.cltdofunc` `skills.Defiance.cltdofunc` `skills.Resist Cold.cltdofunc` `skills.Blessed Aim.cltdofunc` `skills.Cleansing.cltdofunc` `skills.Resist Lightning.cltdofunc` `skills.Concentration.cltdofunc` `skills.Holy Freeze.cltdofunc` `skills.Vigor.cltdofunc` `skills.Sanctuary.cltdofunc` `skills.Meditation.cltdofunc` `skills.Fanaticism.cltdofunc` `skills.Conviction.cltdofunc` `skills.Redemption.cltdofunc` `skills.Salvation.cltdofunc` `skills.Holy Fire Fire Golem.cltdofunc` `skills.Holy Freeze Korlic.cltdofunc` `skills.Holy Fire Sanctuaryboss.cltdofunc` `skills.Energy Shield SelfAura.cltdofunc` `skills.Chilling Armor SelfAura.cltdofunc` |
| Function numbers of the exact data rows (Monster frenzy, Baal Corpse Explode client start, `*12` server hit, and `skilldelay`) | `skills.MonFrenzy.srvdofunc` `skills.MonFrenzy.srvstfunc` `skills.BloodLordFrenzy.srvdofunc` `skills.Baal Corpse Explode.cltstfunc` |
| Multiple Shot, Multiple Shot Proc and TraitorBossStunSpear: the do function is core-rules' slot 190 | `skills.Multiple Shot.srvdofunc` `skills.Multiple Shot Proc.srvdofunc` `skills.TraitorBossStunSpear.srvdofunc` |
| Missile skills on D2R's Teeth path: calc3 is 0, so every missile damages | `skills.Magic Arrow.calc3` `skills.Fire Arrow.calc3` `skills.Cold Arrow.calc3` `skills.Teeth.calc3` `skills.Bone Spear.calc3` `skills.Holy Bolt.calc3` `skills.PrimePoisonball.calc3` `skills.Shock Wave.calc3` `skills.Catapult Charged Ball.calc3` `skills.Ice Barrage.calc3` `skills.UnravelerBossMultiShot.calc3` `skills.TraitorBossConeJab.calc3` `skills.TraitorBossStunSpear.calc3` `skills.ArcherBossCageShot.calc3` `skills.RathmaBoneSpear.calc3` `skills.Shock Wave Boss.calc3` `skills.Teeth Rathma.calc3` `skills.BruteShockWave.calc3` `skills.UberMadawcOWAxe.calc3` `skills.Bone Spear Serpent.calc3` `skills.ZharBarrage.calc3` `skills.Merc Magic Arrow.calc3` `skills.Bone Spear Putrid Defiler.calc3` |
| Strafe, Mephisto's bolts and Frost Nova, and Blood Raven's arrow are drawn with the missile that hits | `skills.Strafe.cltmissile[ab]` `skills.MephFrostNova.cltmissilea` `skills.PrimeBolt.cltmissilea` `skills.BloodRavenImmo.cltmissile` |
| Fend draws all three of its attacks | `skills.Fend.cltstfunc` |
| Fire Ball Ashen Boss, DjinnBoss Poison Bolt: no server do function | `skills.Fire Ball Ashen Boss.srvdofunc` `skills.Fire Ball Ashen Boss.calc3` `skills.DjinnBoss Poison Bolt.srvdofunc` `skills.DjinnBoss Poison Bolt.calc3` |
| Hydra and Lesser Hydra: calc1 holds the duration | `skills.Hydra.calc1` `skills.Lesser Hydra.calc1` |
| Skills whose calc1 holds PD2's own value: monster hydras, Telekinesis, Confuse, Blessed Hammer | `skills.MonHydra.calc1` `skills.Hydra Throne Boss.calc1` `skills.Tentacle.calc1` `skills.ExtraDrop.calc1` `skills.Telekinesis.calc1` `skills.Confuse.calc1` `skills.Blessed Hammer.calc1` |
| PD2 cells that name a row no table defines, or hold a note in a number column, are blank; two property codes are lowercased | `skills.Bash.srvmissilea` `skills.Bash.srvmissileb` `skills.Whirlwind.aurastat2` `skills.Blade Dance.aurastat2` `skills.Skeleton Splash.skilldesc` `skills.Holy Light.srvmissilea` `skills.RathmaSummon.summon` `skills.RathmaBoneSpear.castoverlay` |
| Cyclone Armor (monster) aura stat formulas: one stray closing bracket removed | `skills.Cyclone ArmorMon.aurastatcalc1` `skills.Cyclone ArmorMon.aurastatcalc2` |
| Dark Pact's damage synergy sum sits in calc2 | `skills.Dark Pact.calc2` `skills.Dark Pact.EDmgSymPerCalc` |
| Howl, War Cry, Howl Monster and FingermageBossShockWave: the nova radius sits in calc1 (the shock wave's 16 sits in calc3) | `skills.Howl.calc1` `skills.Howl.calc3` `skills.War Cry.calc1` `skills.War Cry.calc3` `skills.Howl Monster.calc1` `skills.Howl Monster.calc3` `skills.FingermageBossShockWave.calc1` `skills.FingermageBossShockWave.calc3` |
| Howl's fear and Shock Wave's stun have their length in the calc cells D2R reads | `skills.Howl.calc2` `skills.Howl.calc3` `skills.Howl Monster.calc2` `skills.Howl Monster.calc3` `skills.Shock Wave.calc4` `skills.Shock Wave Boss.calc4` `skills.FingermageBossShockWave.calc4` |
| Megademon Armageddon boss synergy names Eruption, not Fissure | `skills.MegademonArmaBoss.DmgSymPerCalc` `skills.MegademonArmaBoss.EDmgSymPerCalc` |
| IskatuMagicOrb and SharptoothUnholyOrb deal magic damage | `skills.IskatuMagicOrb.EType` `skills.SharptoothUnholyOrb.EType` |
| Monster charges take their speed from calc2 | `skills.MonCharge.calc2` `skills.BaalMinionBossCharge.calc2` `skills.LucionCharge.calc2` |
| Combustion cast by an item on attack is drawn where it burns | `skills.Combustion.ItemCltEffect` |
| Boolean flag cells PD2 writes as 10, 2 and 6 hold 1 | `skills.FingermageBossNova.ItemTgtDo` `skills.RathmaTeethNova.ItemTgtDo` `skills.LeoricSummonNova.ItemTgtDo` |
| Bone Wall `calc2` reads `par3`, monpreset Act 3 `rathma` reads `place_nothing`, state `black` colorshift reads 74 | `skills.Bone Wall.calc2` |
| Ruins of Viz'jun boss minions' buff: no client function | `skills.UnravelerMinionBuff.cltdofunc` |
| Raise Skeleton warrior shield chance is read from `calc2` | `skills.Raise Skeleton.calc2` |
| Raise Skeletal Mage keeps its missile at levels 1 to 3 without Skeleton Mastery | `skills.Raise Skeletal Mage.sumsk1calc` |
