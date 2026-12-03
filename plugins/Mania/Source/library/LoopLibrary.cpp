#include "LoopLibrary.h"
#include "KeyDetect.h"

namespace mania
{
namespace
{
    const char* const zipSeparator = "::";

    std::optional<LoopInfo> analyse (const juce::String& id, const juce::String& fileName, const juce::String& packPath,
                                     juce::AudioFormatManager& formats, bool userLoop)
    {
        auto parsed = parseFileName (fileName);
        if (userLoop)
        {
            // The user chose this file: never exclude it, and treat an unnamed loop as LEAD.
            parsed.excluded = false;
            if (parsed.type == LoopType::None)
                parsed.type = LoopType::Lead;
        }
        if (parsed.excluded || parsed.type == LoopType::None)
            return std::nullopt;   // the name decides: one-shots, FX and unnamed files get no lane

        auto reader = LoopLibrary::createReader (id, formats);
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
            return std::nullopt;

        const double seconds = (double) reader->lengthInSamples / reader->sampleRate;
        const auto tempo = resolveTempo (seconds, parsed.bpm);
        if (! tempo)
            return std::nullopt;

        LoopInfo info;
        info.id = id;
        info.fileName = fileName;
        info.packPath = packPath;
        info.type = parsed.type;
        info.key = parsed.key;
        info.bpm = tempo->bpm;
        info.bars = tempo->bars;
        info.bpmFromName = parsed.bpm.has_value();
        info.userLoop = userLoop;

        // No key in the name: listen for one on the loops KEY can retune (and on the user's own loop).
        const bool tonal = info.type == LoopType::Bass || info.type == LoopType::Lead
                        || (userLoop && info.type != LoopType::Kick && info.type != LoopType::Hats
                                     && info.type != LoopType::Clap && info.type != LoopType::Tops);
        if (! info.key.isValid() && tonal)
        {
            const auto detected = detectKey (*reader, juce::jmin (seconds, 12.0));
            if (detected.key.isValid())
            {
                info.key = detected.key;
                info.keyDetected = true;
            }
        }
        return info;
    }
}

LoopLibrary::LoopLibrary() : juce::Thread ("Mania pack scanner")
{
    formats.registerBasicFormats();
    startThread (juce::Thread::Priority::low);   // sleeps until setPacks() wakes it
}

LoopLibrary::~LoopLibrary()
{
    signalThreadShouldExit();
    juce::Thread::notify();
    stopThread (4000);
}

bool LoopLibrary::isAudioFileName (const juce::String& name)
{
    const auto lower = name.toLowerCase();
    if (lower.startsWith ("._"))   // macOS resource forks in zips
        return false;
    for (auto* ext : { ".wav", ".wave", ".aif", ".aiff", ".mp3", ".flac", ".ogg" })
        if (lower.endsWith (ext))
            return true;
    return false;
}

juce::String LoopLibrary::displayName (const juce::String& loopId)
{
    const auto path = loopId.contains (zipSeparator) ? loopId.fromLastOccurrenceOf (zipSeparator, false, false) : loopId;
    return path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
}

std::unique_ptr<juce::AudioFormatReader> LoopLibrary::createReader (const juce::String& loopId, juce::AudioFormatManager& formats)
{
    if (! loopId.contains (zipSeparator))
        return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (juce::File (loopId)));

    const juce::File zipFile (loopId.upToFirstOccurrenceOf (zipSeparator, false, false));
    const auto entryName = loopId.fromFirstOccurrenceOf (zipSeparator, false, false);

    juce::ZipFile zip (zipFile);
    const int index = zip.getIndexOfFileName (entryName);
    if (index < 0)
        return nullptr;

    std::unique_ptr<juce::InputStream> entry (zip.createStreamForEntry (index));
    if (entry == nullptr)
        return nullptr;

    // Loops are small: decompress into memory so readers can seek freely.
    juce::MemoryBlock data;
    entry->readIntoMemoryBlock (data);
    // The stream must own the bytes: the reader outlives this function.
    return std::unique_ptr<juce::AudioFormatReader> (
        formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (std::move (data))));
}

bool LoopLibrary::isSingleFilePack (const juce::File& f)
{
    return f.existsAsFile() && isAudioFileName (f.getFileName());
}

std::vector<LoopInfo> LoopLibrary::scanPack (const juce::String& packPath, juce::AudioFormatManager& formats,
                                             std::function<void (int, int)> progress, std::function<bool()> shouldStop)
{
    std::vector<LoopInfo> loops;
    const juce::File pack (packPath);

    struct Item { juce::String id, name; };
    std::vector<Item> items;

    if (pack.isDirectory())
    {
        for (const auto& entry : juce::RangedDirectoryIterator (pack, true, "*", juce::File::findFiles))
            if (isAudioFileName (entry.getFile().getFileName()))
                items.push_back ({ entry.getFile().getFullPathName(), entry.getFile().getFileName() });
    }
    else if (pack.existsAsFile() && pack.hasFileExtension ("zip"))
    {
        juce::ZipFile zip (pack);
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* e = zip.getEntry (i);
            if (e == nullptr || e->filename.startsWith ("__MACOSX") || e->filename.endsWithChar ('/'))
                continue;
            const auto name = displayName (e->filename);
            if (isAudioFileName (name))
                items.push_back ({ pack.getFullPathName() + zipSeparator + e->filename, name });
        }
    }

    else if (isSingleFilePack (pack))
    {
        items.push_back ({ pack.getFullPathName(), pack.getFileName() });
    }

    const bool userLoop = isSingleFilePack (pack);
    std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.id < b.id; });

    for (size_t i = 0; i < items.size(); ++i)
    {
        if (shouldStop && shouldStop())
            break;
        if (progress && (i % 16 == 0))
            progress ((int) i, (int) items.size());
        if (auto info = analyse (items[i].id, items[i].name, packPath, formats, userLoop))
            loops.push_back (std::move (*info));
    }
    return loops;
}

//==============================================================================
void LoopLibrary::setPacks (const juce::StringArray& packPaths)
{
    {
        std::lock_guard<std::mutex> g (lock);
        packs = packPaths;
    }
    rebuildPool();
    postChange();
    juce::Thread::notify();   // wake the scanner; it re-checks the pack list
}

void LoopLibrary::run()
{
    while (! threadShouldExit())
    {
        juce::String next;
        {
            std::lock_guard<std::mutex> g (lock);
            for (auto& p : packs)
                if (cache.find (p) == cache.end())
                {
                    next = p;
                    break;
                }
        }

        if (next.isEmpty())
        {
            if (scanning.exchange (false))
                postChange();
            wait (-1);   // until setPacks() or shutdown
            continue;
        }

        scanning = true;
        const auto packName = juce::File (next).getFileNameWithoutExtension();
        auto loops = scanPack (next, formats,
            [this, packName] (int done, int total)
            {
                {
                    std::lock_guard<std::mutex> g (lock);
                    status = "Scanning " + packName + " ... " + juce::String (done) + " / " + juce::String (total);
                }
                postChange();
            },
            [this] { return threadShouldExit(); });

        if (threadShouldExit())
            break;

        {
            std::lock_guard<std::mutex> g (lock);
            cache[next] = std::move (loops);
            status.clear();
        }
        rebuildPool();
        postChange();
    }
}

void LoopLibrary::rebuildPool()
{
    std::lock_guard<std::mutex> g (lock);
    pool.clear();
    for (auto& p : packs)
        if (auto it = cache.find (p); it != cache.end())
            pool.insert (pool.end(), it->second.begin(), it->second.end());
}

void LoopLibrary::postChange()
{
    juce::MessageManager::callAsync ([safe = juce::WeakReference<LoopLibrary> (this)]
    {
        if (auto* self = safe.get())
            if (self->onChange)
                self->onChange();
    });
}

std::vector<LoopInfo> LoopLibrary::getPool() const
{
    std::lock_guard<std::mutex> g (lock);
    return pool;
}

std::optional<LoopInfo> LoopLibrary::findLoop (const juce::String& id) const
{
    std::lock_guard<std::mutex> g (lock);
    for (auto& l : pool)
        if (l.id == id)
            return l;
    return std::nullopt;
}

bool LoopLibrary::isPackScanned (const juce::String& packPath) const
{
    std::lock_guard<std::mutex> g (lock);
    return cache.find (packPath) != cache.end();
}

bool LoopLibrary::isScanning() const { return scanning.load(); }

juce::String LoopLibrary::getStatus() const
{
    std::lock_guard<std::mutex> g (lock);
    return status;
}

int LoopLibrary::getNumPacks() const
{
    std::lock_guard<std::mutex> g (lock);
    return packs.size();
}
}
