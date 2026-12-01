// Озвучка реплик вокалоидом: строка из lines_<язык>.txt → проект OpenUtau Projects/<id>_<язык>.ustx →
// Content/Data/Sounds/Voice/<id>_<язык>.wav. Языки — ru и en, голоса — A (радио и врач) и B (медсестра).
// Запуск из корня репозитория: dotnet run --project Tools\VoiceRender [-- id id ...]
// Проект .ustx собирается из текста, только если его ещё нет: правки, сделанные в окне OpenUtau, не затираются.
using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.Loader;
using System.Text.RegularExpressions;
using NAudio.Wave;
using NAudio.Wave.SampleProviders;
using OpenUtau.Api;
using OpenUtau.Classic;
using OpenUtau.Core;
using OpenUtau.Core.Format;
using OpenUtau.Core.Util;
using OpenUtau.Core.G2p;
using OpenUtau.Core.Render;
using OpenUtau.Core.Ustx;
using Serilog;

static class Program {
    const string OpenUtauDir = @"C:\Program Files\OpenUtau";
    const string BanksDir = @"D:\VoiceBanks\Singers";  // банки — здесь (OpenUtau ещё смотрит в Документы\OpenUtau\Singers)
    static readonly string[] Languages = { "ru", "en" };

    // Голос и язык → банк, фонемайзер OpenUtau (его метка) и основа высоты речи.
    record Voice(string singer, string phonemizer, int baseTone);
    static readonly Dictionary<(string voice, string lang), Voice> Voices = new() {
        [("A", "ru")] = new("KEIRO black", "RU CVC", 47),          // B2 — низкий мужской (запись банка G2–C4)
        [("A", "en")] = new("KEIRO ethereal 2.0", "EN ARPA+", 47), // тот же голос; английский банк записан на C3
        [("B", "ru")] = new("筆音クミ - Russian", "RU CVC", 57),      // A3 — женский (запись A3–D5)
        [("B", "en")] = new("筆音クミ - English", "EN VCCV", 57),
    };

    // Речь нотами: каждый слог — нота, высота плавно опускается к концу фразы.
    const int StartLift = 2;        // начало фразы выше основы на столько полутонов
    const int FinalDrop = 2;        // последний слог ниже основы; у вопроса — выше на FinalRise
    const int FinalRise = 3;
    // Темп — под ленту, которая печатает 16 букв в секунду: 150 тиков при 120 BPM ≈ 0,16 с на слог.
    const int SyllableTicks = 150;
    const int FinalTicks = 260;     // последний слог фразы тянется дольше
    const int CommaRestTicks = 110, StopRestTicks = 300, DashRestTicks = 190;

    const int OutRate = 48000;      // как остальные записи игры (Tools/prepare_sounds.py)
    const double PeakDb = -1.0;
    const double SilenceDb = -45.0; // тишина в начале и конце обрезается до этого уровня
    const int MarginMs = 30;

    static void Main(string[] args) {
        // Библиотеки OpenUtau — из его папки.
        AssemblyLoadContext.Default.Resolving += (ctx, name) => {
            var path = Path.Combine(OpenUtauDir, name.Name + ".dll");
            return File.Exists(path) ? ctx.LoadFromAssemblyPath(path) : null;
        };
        // Родные библиотеки — тоже из его папки: в Windows\System32 лежит старый onnxruntime.dll, и без этого грузится он.
        foreach (var lib in new[] { "onnxruntime", "worldline" }) {
            System.Runtime.InteropServices.NativeLibrary.Load(Path.Combine(OpenUtauDir, lib + ".dll"));
        }
        // Банки UTAU пишут oto.ini и character.txt в shift_jis; без этого .NET такую кодировку не знает.
        System.Text.Encoding.RegisterProvider(System.Text.CodePagesEncodingProvider.Instance);
        // С этим файлом OpenUtau считает себя установленным и берёт настройки из Документы\OpenUtau.
        File.WriteAllText(Path.Combine(AppContext.BaseDirectory, "installed.txt"), "");
        Run(args);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]  // типы OpenUtau загружаются только после подписки выше
    static void Run(string[] only) {
        var root = Directory.GetCurrentDirectory();
        if (!File.Exists(Path.Combine(root, "Unmoored.uproject"))) {
            throw new InvalidOperationException("Запускать из корня репозитория (D:\\Unmoored).");
        }
        var toolDir = Path.Combine(root, "Tools", "VoiceRender");
        var projectsDir = Path.Combine(toolDir, "Projects");
        var voiceDir = Path.Combine(root, "Content", "Data", "Sounds", "Voice");
        var tempDir = Path.Combine(root, "Saved", "VoiceRender", "mix");
        Directory.CreateDirectory(projectsDir);
        Directory.CreateDirectory(voiceDir);
        Directory.CreateDirectory(tempDir);

        // Ошибки OpenUtau (не найден семпл, сбой фонемайзера) — в консоль.
        Log.Logger = new LoggerConfiguration().MinimumLevel.Error().WriteTo.Console().CreateLogger();
        Preferences.Default.AdditionalSingerPath = BanksDir;  // только в памяти: настройки OpenUtau не сохраняются
        var scheduler = new MainThreadScheduler();
        ToolsManager.Inst.Initialize();
        SingerManager.Inst.Initialize();
        DocManager.Inst.Initialize(Thread.CurrentThread, scheduler);
        DocManager.Inst.PostOnUIThread = scheduler.Post;
        var errors = new ErrorCollector();
        DocManager.Inst.AddSubscriber(errors);
        var english = new ArpabetG2p();  // считает слоги английских слов

        int failed = 0;
        foreach (var lang in Languages) {
            var linesPath = Path.Combine(toolDir, $"lines_{lang}.txt");
            if (!File.Exists(linesPath)) {
                continue;
            }
            foreach (var (id, voiceId, text) in ReadLines(linesPath)) {
                if (only.Length > 0 && !only.Contains(id)) {
                    continue;
                }
                var name = $"{id}_{lang}";
                try {
                    var ustx = Path.Combine(projectsDir, name + ".ustx");
                    if (!File.Exists(ustx)) {
                        var voice = Voices[(voiceId, lang)];
                        var singer = SingerManager.Inst.Singers.Values.FirstOrDefault(s => s.Name == voice.singer)
                            ?? throw new InvalidOperationException($"нет банка «{voice.singer}» в {BanksDir} и {PathManager.Inst.SingersPath}");
                        var phonemizer = PhonemizerFactory.GetAll().FirstOrDefault(f => f.tag == voice.phonemizer)
                            ?? throw new InvalidOperationException($"нет фонемайзера {voice.phonemizer}");
                        var phrases = Phrases(text, lang == "en" ? w => EnglishSyllables(english, w) : RussianSyllables);
                        Ustx.Save(ustx, BuildProject(name, phrases, singer, phonemizer, voice.baseTone));
                    }
                    var mix = Path.Combine(tempDir, name + ".wav");
                    Render(ustx, mix, scheduler, errors);
                    var seconds = Finish(mix, Path.Combine(voiceDir, name + ".wav"));
                    Console.WriteLine($"{name}.wav  {seconds:0.00} с");
                } catch (Exception e) {
                    failed++;
                    Console.WriteLine($"{name}: ОШИБКА {e.Message}");
                }
            }
        }
        Environment.Exit(failed == 0 ? 0 : 1);
    }

    // Строка файла: id, голос (A или B), текст — через табуляцию. Строки с # — комментарии.
    static IEnumerable<(string id, string voice, string text)> ReadLines(string path) {
        foreach (var line in File.ReadAllLines(path)) {
            if (line.Length == 0 || line.StartsWith('#')) {
                continue;
            }
            var cols = line.Split('\t');
            yield return (cols[0], cols[1], cols[2]);
        }
    }

    // Слово — нота со словом и по ноте «+» на каждый следующий слог; так фонемайзер раскладывает слоги по нотам.
    static UProject BuildProject(string name, List<Phrase> phrases, USinger singer, PhonemizerFactory phonemizer, int baseTone) {
        var project = Ustx.Create();
        var track = project.tracks[0];
        track.TrackName = name;
        track.Singer = singer;
        track.Phonemizer = phonemizer.Create();
        track.RendererSettings.renderer = Renderers.WORLDLINE_R;
        var part = new UVoicePart { name = name, trackNo = 0, position = 0 };
        project.parts.Add(part);

        int tick = 0;
        foreach (var phrase in phrases) {
            int total = phrase.words.Sum(w => w.syllables);
            int k = 0;
            foreach (var word in phrase.words) {
                for (int s = 0; s < word.syllables; s++, k++) {
                    bool last = k == total - 1;
                    int tone = last
                        ? baseTone + (phrase.question ? FinalRise : -FinalDrop)
                        : baseTone + (int)Math.Round(StartLift * (1.0 - (double)k / Math.Max(1, total - 1)));
                    int ticks = last ? FinalTicks : SyllableTicks;
                    var note = project.CreateNote(tone, tick, ticks);
                    note.lyric = s == 0 ? word.lyric : "+";
                    note.vibrato.length = 0;
                    part.notes.Add(note);
                    tick += ticks;
                }
            }
            tick += phrase.restTicks;
        }
        part.Duration = tick + 480;
        return project;
    }

    record Word(string lyric, int syllables);
    record Phrase(List<Word> words, bool question, int restTicks);

    // Фраза кончается на знаке препинания. Слово без гласных («с», «в») пишется слитно со следующим: отдельной нотой
    // фонемайзер добавил бы гласную («сы тех»). Если слово читается неверно, после него в тексте пишут произношение
    // в квадратных скобках фонемами банка: «с тех [s' t' e h]», «read [r eh d]» — слоги тогда считаются по гласным в скобках.
    static List<Phrase> Phrases(string text, Func<string, int> syllables) {
        var result = new List<Phrase>();
        var words = new List<Word>();
        string pending = "";
        foreach (Match m in Regex.Matches(text.ToLowerInvariant(), @"(?:[а-яё]+|[a-z]+(?:'[a-z]+)?)(?: ?\[[^\]]*\])?|[.,:;!?…—]")) {
            var t = m.Value;
            if (char.IsLetter(t[0])) {
                int n = syllables(t);
                if (n == 0) {
                    pending += t;
                } else {
                    words.Add(new Word(pending + t, n));
                    pending = "";
                }
                continue;
            }
            if (words.Count == 0) {
                continue;
            }
            int rest = t switch { "," or ":" or ";" => CommaRestTicks, "—" or "…" => DashRestTicks, _ => StopRestTicks };
            result.Add(new Phrase(words, t == "?", rest));
            words = new List<Word>();
        }
        if (words.Count > 0) {
            result.Add(new Phrase(words, false, 0));
        }
        return result;
    }

    static string[] Hint(string word) {
        int i = word.IndexOf('[');
        return i < 0 ? null : word[i..].Split(' ', '[', ']').Where(p => p.Length > 0).ToArray();
    }

    // Русский слог — гласная буква; в подсказке — гласная фонема банка (a, e, i, o, u, y).
    static int RussianSyllables(string word) =>
        Hint(word)?.Count(p => "aeiouy".Contains(p[0])) ?? word.Count(c => "аеёиоуыэюя".Contains(c));

    // Английский слог — гласная по словарю ARPAbet OpenUtau (по нему же слова читает фонемайзер).
    static int EnglishSyllables(ArpabetG2p g2p, string word) {
        var phonemes = Hint(word) ?? g2p.Query(word);
        return phonemes?.Count(p => g2p.IsVowel(p)) ?? Regex.Matches(word, "[aeiouy]+").Count;
    }

    static void Render(string ustx, string mixPath, MainThreadScheduler scheduler, ErrorCollector errors) {
        var project = Formats.ReadProject(new[] { ustx }) ?? throw new InvalidOperationException("проект не читается");
        errors.Clear();
        DocManager.Inst.ExecuteCmd(new LoadProjectNotification(project));
        project.ValidateFull();
        // Фонемайзер отвечает из своего потока, фразы для рендера строятся в фоне: ждём и то и другое.
        var parts = project.parts.OfType<UVoicePart>().ToList();
        scheduler.RunUntil(() => parts.All(p => p.PhonemesUpToDate), TimeSpan.FromMinutes(1));
        project.ValidateFull();
        try {
            scheduler.RunUntil(() => parts.All(p => p.renderPhrases.Count > 0), TimeSpan.FromSeconds(30));
        } catch (TimeoutException) {
            throw new InvalidOperationException($"фонемайзер не дал ни одной фразы (фонем: {parts.Sum(p => p.phonemes.Count)}): проверьте певца и текст");
        }
        var task = PlaybackManager.Inst.RenderMixdown(project, mixPath);
        scheduler.RunUntil(() => task.IsCompleted, TimeSpan.FromMinutes(5));
        if (errors.Count > 0) {
            throw new InvalidOperationException(errors.Text);
        }
    }

    // Микс OpenUtau (44,1 кГц, стерео) → моно 48 кГц, без тишины по краям, пик −1 дБ, 16 бит. Возвращает длину в секундах.
    static double Finish(string mixPath, string outPath) {
        float[] mono;
        WaveFormat format;
        using (var reader = new WaveFileReader(mixPath)) {
            format = reader.WaveFormat;
            var provider = reader.ToSampleProvider();
            var frames = new List<float>();
            var buffer = new float[format.Channels * 4096];
            int read;
            while ((read = provider.Read(buffer, 0, buffer.Length)) > 0) {
                for (int i = 0; i < read; i += format.Channels) {
                    float sum = 0;
                    for (int c = 0; c < format.Channels; c++) {
                        sum += buffer[i + c];
                    }
                    frames.Add(sum / format.Channels);
                }
            }
            mono = frames.ToArray();
        }
        var resampler = new WdlResamplingSampleProvider(new ArraySampleProvider(mono, format.SampleRate), OutRate);
        var samples = new List<float>();
        var chunk = new float[4096];
        int n;
        while ((n = resampler.Read(chunk, 0, chunk.Length)) > 0) {
            samples.AddRange(chunk.Take(n));
        }

        float peak = samples.Count == 0 ? 0 : samples.Max(Math.Abs);
        if (peak <= 0) {
            throw new InvalidOperationException("в записи тишина");
        }
        float threshold = peak * (float)Math.Pow(10, SilenceDb / 20);
        int margin = OutRate * MarginMs / 1000;
        int first = Math.Max(0, samples.FindIndex(s => Math.Abs(s) > threshold) - margin);
        int end = Math.Min(samples.Count, samples.FindLastIndex(s => Math.Abs(s) > threshold) + margin);
        float gain = (float)Math.Pow(10, PeakDb / 20) / peak;
        var trimmed = samples.GetRange(first, end - first).Select(s => s * gain).ToArray();

        using (var writer = new WaveFileWriter(outPath, new WaveFormat(OutRate, 16, 1))) {
            writer.WriteSamples(trimmed, 0, trimmed.Length);
        }
        return (double)trimmed.Length / OutRate;
    }
}

// Очередь задач «главного потока»: OpenUtau отправляет туда ответы фонемайзера и шаги рендера, Main их выполняет.
sealed class MainThreadScheduler : TaskScheduler {
    readonly BlockingCollection<Task> queue = new();
    readonly Thread owner = Thread.CurrentThread;

    public void Post(Action action) => Task.Factory.StartNew(action, CancellationToken.None, TaskCreationOptions.None, this);

    public void RunUntil(Func<bool> done, TimeSpan timeout) {
        var deadline = DateTime.UtcNow + timeout;
        while (!done()) {
            if (DateTime.UtcNow > deadline) {
                throw new TimeoutException("OpenUtau не ответил вовремя");
            }
            if (queue.TryTake(out var task, 50)) {
                TryExecuteTask(task);
            }
        }
        while (queue.TryTake(out var task)) {
            TryExecuteTask(task);
        }
    }

    protected override void QueueTask(Task task) => queue.Add(task);
    protected override bool TryExecuteTaskInline(Task task, bool wasQueued) => !wasQueued && Thread.CurrentThread == owner && TryExecuteTask(task);
    protected override IEnumerable<Task> GetScheduledTasks() => queue.ToArray();
}

sealed class ErrorCollector : ICmdSubscriber {
    readonly List<string> errors = new();
    public int Count { get { lock (errors) return errors.Count; } }
    public string Text { get { lock (errors) return string.Join("; ", errors); } }
    public void Clear() { lock (errors) errors.Clear(); }

    public void OnNext(UCommand cmd, bool isUndo) {
        if (cmd is ErrorMessageNotification e) {
            // В тексте исключения — причина от OpenUtau, например «Oto error: cutoff before offset iy dx» (битый семпл банка).
            lock (errors) errors.Add((e.message + " " + e.e?.Message).Replace('\n', ' '));
        }
    }
}

sealed class ArraySampleProvider : ISampleProvider {
    readonly float[] data;
    int position;
    public ArraySampleProvider(float[] data, int rate) { this.data = data; WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(rate, 1); }
    public WaveFormat WaveFormat { get; }
    public int Read(float[] buffer, int offset, int count) {
        int n = Math.Min(count, data.Length - position);
        Array.Copy(data, position, buffer, offset, n);
        position += n;
        return n;
    }
}
