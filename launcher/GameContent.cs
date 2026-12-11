namespace StuntRaceFX.Launcher;

internal enum RaceStyle { Original, N64, Remastered }
internal enum EventSpeed { Entry, Sport, Pro }
internal enum DogfightDifficulty { Easy, Normal, Hard }
internal sealed record SpeedOption(EventSpeed Speed, string Label)
{
    public override string ToString() => Label;
}

internal sealed record GameCourse(string Id, string Name, int ReplayPhases, int MinimumContentVersion, int VrVersion = GameContent.AllCoursesVrVersion)
{
    public string ContentSection => GameContent.IsCustomCourse(Id) ? GameContent.CustomSection : GameContent.OfficialSection;
    public override string ToString() => Name;
}

internal static class GameContent
{
    internal const string OfficialSection = "Official";
    internal const string CustomSection = "Custom add-ons";
    internal const int CustomContentVersion = 120;
    internal const string CustomCar = "kestrel"; // Stable save and network ID.
    internal const string CustomCarName = "HILLY";
    internal const string CargoCar = "cargo";
    internal const string LunarRover = "lunar-rover";
    internal const int LunarRoverVersion = 139;
    internal const string RallyTruck = "rally-truck";
    internal const int RallyTruckVersion = 147;
    internal const string FlightCar = "tern-7", FlightTrack = "caldera-run";
    internal const int FlightRulesRevision = 12, CalderaRunRingCount = 25, DogfightCoopWaves = 5, MaxDogfightCoopWaves = 20;
    internal const int DefaultRaceLaps = 3, MaxRaceLaps = 9;
    internal static int RaceLaps(LauncherSettings s) => s.QuickRaceLaps > 0 ? Math.Clamp(s.QuickRaceLaps, 1, MaxRaceLaps) : DefaultRaceLaps;
    internal static DogfightDifficulty AiDifficulty(DogfightDifficulty difficulty) =>
        Enum.IsDefined(difficulty) ? difficulty : DogfightDifficulty.Easy;
    internal const int DefaultKillLimit = 5, MaxKillLimit = 15;
    internal const string DogfightCoopName = "Dogfight Co-op";
    internal static readonly string[] CoopWaveChoices = ["Endless", .. Enumerable.Range(1, MaxDogfightCoopWaves).Select(waves => waves.ToString())];
    internal static int CoopWaves(int waves) => waves is >= 0 and <= MaxDogfightCoopWaves ? waves : DogfightCoopWaves;
    internal static string CoopWaveLabel(int waves) => waves == 0 ? "Endless" : $"{waves} enemy {(waves == 1 ? "wave" : "waves")}";
    internal static readonly string[] FlightModes = ["Race", "Dogfight", DogfightCoopName];
    internal static int KillLimit(int value) => Math.Clamp(value, 1, MaxKillLimit);
    internal static int DogfightGoal(LauncherSettings settings) => settings.FlightDogfight && !settings.FlightDogfightCoop ? KillLimit(settings.FlightKillLimit) : 0;
    internal const string WatercraftEvent = "coral-wake", Skimmer = "skimmer", Switchback = "switchback";
    internal const int WatercraftRulesRevision = 12;
    internal const int CoralWakeGateCount = 20, CoralWakeRaceLaps = 3;
    internal static readonly string[] WatercraftModels = [Skimmer, Switchback];
    internal static bool IsEvent(string? course) => course is FlightTrack or WatercraftEvent;
    internal static string? VehicleEvent(string? id) => id switch
    {
        FlightCar => FlightTrack, Skimmer or Switchback => WatercraftEvent, _ => null
    };
    internal static string VehicleSection(string id) => VehicleEvent(id) switch
    {
        FlightTrack => "Custom air", WatercraftEvent => "Custom water",
        _ => CustomCars.Contains(id) ? "Custom land" : OfficialSection
    };
    internal static readonly EventSpeed[] EventSpeeds = [EventSpeed.Entry, EventSpeed.Sport, EventSpeed.Pro];
    internal static SpeedOption[] SpeedOptions(string course) => EventSpeeds.Select(speed => new SpeedOption(speed, SpeedLabel(course, speed))).ToArray();
    internal static EventSpeed ValidSpeed(EventSpeed speed) => EventSpeeds.Contains(speed) ? speed : EventSpeed.Entry;
    internal static string SpeedLabel(string course, EventSpeed speed) => (course, speed) switch
    {
        (FlightTrack, EventSpeed.Entry) => "Trainer · 8 kN",
        (FlightTrack, EventSpeed.Pro) => "Pro · 16 kN",
        (FlightTrack, _) => "Sport · 12 kN",
        (_, EventSpeed.Entry) => "Entry · 90 hp",
        (_, EventSpeed.Pro) => "Pro · 170 hp",
        _ => "Sport · 130 hp"
    };
    internal static EventSpeed SpeedFor(LauncherSettings settings, string course) =>
        ValidSpeed(course == FlightTrack ? settings.FlightSpeed : settings.WatercraftSpeed);
    internal static LauncherSettings WithSpeed(LauncherSettings settings, string course, EventSpeed speed) =>
        course == FlightTrack ? settings with { FlightSpeed = speed } : settings with { WatercraftSpeed = speed };
    internal static string[] EventVehicles(string? course) => course switch
    {
        FlightTrack => [FlightCar], WatercraftEvent => WatercraftModels, _ => []
    };
    internal static string WatercraftModel(string? id) => id == Switchback ? Switchback : Skimmer;
    internal static string VehicleId(string name) => CustomCars.FirstOrDefault(id =>
        string.Equals(DisplayCar(id), name, StringComparison.OrdinalIgnoreCase)) ?? name.ToLowerInvariant();
    internal static string DisplayCar(string id) => id switch
    {
        CustomCar => CustomCarName, CargoCar => "CARGO", LunarRover => "LUNAR ROVER", RallyTruck => "RALLY TRUCK",
        FlightCar => "TERN-7", Skimmer => "SKIMMER", Switchback => "SWITCHBACK", _ => id
    };
    internal static readonly GameCourse CustomCourse = new("ember-mesa", "Ember Mesa", 1655, CustomContentVersion, CustomContentVersion);
    internal static readonly GameCourse CityCourse = new("kasumi-loop", "Kasumi Inner Loop", 2243, 123, 123);
    internal static readonly GameCourse LunarCourse = new("lunar-outpost", "Lunar Outpost", 3253, 138, 138);
    internal static readonly GameCourse CalderaRun = new(FlightTrack, "Caldera Run", 0, 148, int.MaxValue);
    internal static readonly GameCourse CoralWake = new(WatercraftEvent, "Coral Wake", 0, 148, int.MaxValue);
    internal static readonly GameCourse[] CustomCourses = [CustomCourse, CityCourse, LunarCourse];
    internal static readonly string[] CustomCars = [CustomCar, CargoCar, LunarRover, RallyTruck];
    internal static bool IsCar(string id) => id is "4wd" or "coupe" or "f-type" || CustomCars.Contains(id);
    internal static bool IsCustomCourse(string id) => IsEvent(id) || CustomCourses.Any(c => c.Id == id);
    internal static bool IsCustom(string course, string car) => IsCustomCourse(course) || CustomCars.Contains(car);
    internal static int RequiredCustomVersion(string course, string car) => Math.Max(
        Course(course).MinimumContentVersion, car switch
        {
            RallyTruck => RallyTruckVersion, LunarRover => LunarRoverVersion, CargoCar => 121, _ => CustomContentVersion
        });
    internal static bool PreviewNeedsRebuild(GameCourse course, string car, RaceStyle style, int version) =>
        version >= 0 && (version < course.MinimumContentVersion ||
            (IsCustom(course.Id, car) ? version < RequiredCustomVersion(course.Id, car) :
                style != RaceStyle.Original && version < StyleVersion(course.Id, car, style)));
    internal const string RebuildPreviewMessage = "Rebuild game to preview";
    internal static bool AllowsCourse(string id, bool custom) => Courses.Any(c => c.Id == id) || custom && IsCustomCourse(id);
    internal const string DefaultCourse = "easy-ride";
    internal static bool SupportsEnhancedStyles(string course, string car) =>
        IsEvent(course) ? EventVehicles(course).Contains(car) : IsCar(car) && AllowsCourse(course, true);
    internal static int StyleVersion(string course, string car, RaceStyle style) => IsCustom(course, car) ? RequiredCustomVersion(course, car) : car == "f-type" ? FTypeStyleVersion
        : car == "coupe" ? CoupeStyleVersion
        : course == "harbor-city" ? HarborCityStyleVersion
        : course == "sky-ramp" ? SkyRampStyleVersion
        : course == "big-ravine" ? BigRavineStyleVersion
        : course == "lake-side" ? LakeSideStyleVersion
        : course == "night-cruise" ? NightCruiseStyleVersion
        : course == "white-land" ? WhiteLandStyleVersion
        : course == "sea-breeze" ? SeaBreezeStyleVersion
        : course == "kings-forest" ? ForestStyleVersion
        : course == "night-owl" ? NightOwlStyleVersion
        : course == "sunset-valley" ? SunsetStyleVersion
        : course == "aqua-tunnel" ? AquaStyleVersion
        : style == RaceStyle.Remastered ? RemasteredVersion : N64ModeVersion;
    internal static string StylePreview(string course, string car, RaceStyle style, int version)
    {
        var look = style == RaceStyle.N64 && version >= N64CommandVersion ? "n64" : "remastered";
        if (car != "4wd") return $"preview-{course}-{car}-{look}.png";
        return course == DefaultCourse ? $"preview-{look}.png" : $"preview-{course}-{look}.png";
    }
    internal const int OriginalBootVersion = 22;
    internal const int N64ModeVersion = 31;
    internal const int N64CommandVersion = 32;
    internal const int N64RasterVersion = 33;
    internal const int RemasteredVersion = 34;
    internal const int SunLightingVersion = 35;
    internal const int AtmosphereVersion = 37;
    internal const int CameraVersion = 38;
    internal const int IsometricVersion = 40;
    internal const int AquaStyleVersion = 42;
    internal const int SunsetStyleVersion = 44;
    internal const int NightOwlStyleVersion = 45;
    internal const int ForestStyleVersion = 46;
    internal const int SeaBreezeStyleVersion = 48;
    internal const int WhiteLandStyleVersion = 49;
    internal const int NightCruiseStyleVersion = 50;
    internal const int LakeSideStyleVersion = 51;
    internal const int BigRavineStyleVersion = 52;
    internal const int SkyRampStyleVersion = 53;
    internal const int HarborCityStyleVersion = 54;
    internal const int CoupeStyleVersion = 55;
    internal const int FTypeStyleVersion = 56;
    internal const int ChampionshipStyleVersion = 57;
    internal const int StuntStyleVersion = 58;
    internal const int SeamlessVersion = 60;
    internal const int AllCarsVrVersion = 64;
    internal const int NightOwlVrVersion = 65;
    internal const int ClassicRasterVersion = 66;
    internal const int RaceHudVersion = 67;
    internal const int RayShadowsVersion = 70;
    internal const int RayReflectionsVersion = 71;
    internal const int IndirectLightVersion = 72;
    internal const int MaterialFinishVersion = 73;
    internal const int RoadDetailVersion = 74;
    internal const int FullRoadDetailVersion = 75;
    internal const int AquaRoadDetailVersion = 76;
    internal const int SunsetRoadDetailVersion = 77;
    internal const int NightOwlRoadDetailVersion = 78;
    internal const int ForestRoadDetailVersion = 79;
    internal const int SeaBreezeRoadDetailVersion = 80;
    internal const int WhiteLandRoadDetailVersion = 81;
    internal const int NightCruiseRoadDetailVersion = 82;
    internal const int LakeSideRoadDetailVersion = 83;
    internal const int BigRavineRoadDetailVersion = 84;
    internal const int SkyRampRoadDetailVersion = 85;
    internal const int HarborCityRoadDetailVersion = 86;
    internal const int ForestSceneryVersion = 87;
    internal const int ForestCourseSceneryVersion = 88;
    internal const int EasyRideSceneryVersion = 89;
    internal const int SunsetSceneryVersion = 90;
    internal const int AquaSceneryVersion = 91;
    internal const int OwlSceneryVersion = 92;
    internal const int SeaBreezeSceneryVersion = 93;
    internal const int WhiteLandSceneryVersion = 94;
    internal const int NightCruiseSceneryVersion = 95;
    internal const int LakeSideSceneryVersion = 96;
    internal const int BigRavineSceneryVersion = 97;
    internal const int SkyRampSceneryVersion = 98;
    internal const int HarborCitySceneryVersion = 99;
    internal const int WetTireSprayVersion = 100;
    internal const int AllTrackSprayVersion = 101;
    internal const int VolumetricLightingVersion = 102;
    internal const int VrStyleVersion = 103;
    internal const int AllCoursesVrVersion = 104;
    internal const int LanVersion = 107;
    internal const int AquaLanVersion = 108;
    internal const int SunsetLanVersion = 109;
    internal const int NightOwlLanVersion = 110;
    internal const int ForestLanVersion = 111;
    internal const int SeaBreezeLanVersion = 112;
    internal const int WhiteLandLanVersion = 113;
    internal const int NightCruiseLanVersion = 114;
    internal const int LakeSideLanVersion = 115;
    internal const int BigRavineLanVersion = 116;
    internal const int AllSpeedTraxLanVersion = 117;
    internal const int FourDriverLanVersion = 119;
    internal const int EnhancedPhysicsVersion = 124;
    internal const int RacerPhysicsVersion = 144;
    internal const int CurrentVersion = 152;
    internal static string DrivingPhysicsHelp =>
        "Applies to practice, Quick Race and LAN races you host. Hold Shift or the right bumper and steer at speed. " +
        "Blue sparks mean you can release for a boost (0.7 seconds). Gold sparks mean full boost (2 seconds). " +
        "Sustained drifts, drafting behind rivals and hitting destructible props refill boost. " +
        $"Enhanced LAN races require game content {RacerPhysicsVersion} or later on every PC.";
    internal static readonly IReadOnlyDictionary<string, int> LanCourseVersions = new Dictionary<string, int>
    {
        [DefaultCourse] = LanVersion,
        ["aqua-tunnel"] = AquaLanVersion,
        ["sunset-valley"] = SunsetLanVersion,
        ["night-owl"] = NightOwlLanVersion,
        ["kings-forest"] = ForestLanVersion,
        ["sea-breeze"] = SeaBreezeLanVersion,
        ["white-land"] = WhiteLandLanVersion,
        ["night-cruise"] = NightCruiseLanVersion,
        ["lake-side"] = LakeSideLanVersion,
        ["big-ravine"] = BigRavineLanVersion,
        ["sky-ramp"] = AllSpeedTraxLanVersion,
        [CustomCourse.Id] = CustomContentVersion,
        [CityCourse.Id] = CityCourse.MinimumContentVersion,
        [LunarCourse.Id] = LunarCourse.MinimumContentVersion,
        [FlightTrack] = CalderaRun.MinimumContentVersion,
        [WatercraftEvent] = CoralWake.MinimumContentVersion,
        ["harbor-city"] = AllSpeedTraxLanVersion
    };
    internal static bool SupportsVr(GameCourse course, string car, int version) =>
        version >= course.VrVersion &&
        (CustomCars.Contains(car) && version >= RequiredCustomVersion(course.Id, car) || car == "4wd" || (car is "coupe" or "f-type") && version >= AllCarsVrVersion);
    internal const int DefaultCameraDistance = 80, MinCameraDistance = 40, MaxCameraDistance = 160;
    internal static readonly string[] CameraIds = ["chase", "far-chase", "cockpit", "bonnet", "isometric"];
    internal static readonly string[] WeatherIds = ["clear", "partly-cloudy", "overcast", "fog", "rain"];
    internal static readonly GameCourse[] Courses = [
        new("easy-ride", "Easy Ride", 1637, 0, 28),
        new("aqua-tunnel", "Aqua Tunnel", 2206, 2, 30),
        new("sunset-valley", "Sunset Valley", 2117, 3, AllCarsVrVersion),
        new("night-owl", "Night Owl", 2722, 4, NightOwlVrVersion),
        new("kings-forest", "King's Forest", 2245, 5),
        new("sea-breeze", "Sea Breeze", 1958, 6),
        new("white-land", "White Land", 2560, 7),
        new("night-cruise", "Night Cruise", 2364, 8),
        new("lake-side", "Lake Side", 2260, 9),
        new("big-ravine", "Big Ravine", 3034, 10),
        new("sky-ramp", "Sky Ramp", 2811, 11),
        new("harbor-city", "Harbor City", 2613, 12)
    ];

    internal static GameCourse Course(string id) => id switch
    {
        FlightTrack => CalderaRun, WatercraftEvent => CoralWake,
        _ => CustomCourses.Concat(Courses).FirstOrDefault(course => course.Id == id) ?? throw new ArgumentException("Unsupported course.")
    };

    internal static string AssetDirectory(string stage, string course)
    {
        Course(course);
        return course == DefaultCourse || IsCustomCourse(course) ? Path.Combine(stage, "generated") : Path.Combine(stage, "generated", course);
    }

    internal static string CaptureName(string course, string car, RaceStyle style, int version) =>
        course == FlightTrack ? FlightPreviewName(style) : course == WatercraftEvent ? WatercraftPreviewName(style, car) :
        style == RaceStyle.Original ? version >= 2 ? $"preview-{course}-{car}.png" : $"preview-{car}.png"
        : GameContent.StylePreview(course, car, style, version);

    internal static string FlightPreviewName(RaceStyle style) => style switch
    {
        RaceStyle.N64 => "preview-caldera-run-tern-7-n64.png",
        RaceStyle.Remastered => "preview-caldera-run-tern-7-remastered.png",
        _ => "preview-caldera-run-tern-7.png"
    };

    internal static string WatercraftPreviewName(RaceStyle style, string? model = null)
    {
        var vehicle = model == Switchback ? "-switchback" : "";
        var suffix = style == RaceStyle.N64 ? "-n64" : style == RaceStyle.Remastered ? "-remastered" : "";
        return $"preview-coral-wake{vehicle}{suffix}.png";
    }

    internal static string[] FlightStyleArguments(RaceStyle style, bool lowRaster) => style switch
    {
        RaceStyle.N64 => lowRaster ? ["--n64", "--n64-240p"] : ["--n64"],
        RaceStyle.Remastered => ["--remastered"],
        _ => []
    };
}
