#include "ManiaSession.h"
#include "ParameterIDs.hpp"
#include <algorithm>

namespace mania
{
namespace
{
    const juce::Identifier SESSION ("SESSION"), LANES ("LANES"), LANE ("LANE"), PACKS ("PACKS"), PACK ("PACK");
    const juce::Identifier typeId ("type"), loopId ("loop"), cropStartId ("cropStart"), cropLenId ("cropLen"),
                           nudgeId ("nudge"), pathId ("path"), nameId ("name"), seedId ("seed");

    const LoopType defaultLaneTypes[numLanes] = { LoopType::Kick, LoopType::Bass, LoopType::Hats, LoopType::Clap,
                                                  LoopType::Perc, LoopType::Perc, LoopType::Tops, LoopType::Lead,
                                                  LoopType::Vocal };
    constexpr size_t maxCachedRenders = 48;

    juce::String newSessionName()
    {
        return "Session " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M");
    }

    juce::String html (const juce::String& text)
    {
        return text.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;");
    }

    float param (const juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
    {
        if (auto* p = apvts.getRawParameterValue (id))
            return p->load();
        jassertfalse;
        return 0.0f;
    }
}

//==============================================================================
ManiaSession::ManiaSession (juce::AudioProcessorValueTreeState& s, juce::UndoManager& um,
                            std::array<LanePlayer, numLanes>& p)
    : apvts (s), undoManager (um), players (p), state (createDefaultState())
{
    rng.setSeed ((juce::int64) state.getProperty (seedId).toString().getLargeIntValue());
    state.addListener (this);
    for (auto* id : { ParameterIDs::keyOn, ParameterIDs::keyRoot, ParameterIDs::keyScale })
        apvts.addParameterListener (id, this);

    library.onChange = [this]
    {
        // First loops in an empty session: spin straight away (one undo step, like pressing SPIN).
        const int poolSize = (int) library.getPool().size();
        bool allEmpty = true;
        for (int i = 0; i < numLanes; ++i)
            allEmpty = allEmpty && lane (i).getProperty (loopId).toString().isEmpty();
        if (lastPoolSize == 0 && poolSize > 0 && allEmpty)
        {
            spinAll();
            toasts.add ("<b>" + juce::String (poolSize) + " loops</b> sorted into 9 lanes");
        }
        else if (poolSize > lastPoolSize && lastPoolSize > 0)
        {
            toasts.add ("Pack blended in: <b>" + juce::String (poolSize) + " loops</b> in the pool. What you hear didn't change.");
        }
        lastPoolSize = poolSize;

        allDirty = true;
        changed();
        triggerAsyncUpdate();
    };

    startTimerHz (20);
}

ManiaSession::~ManiaSession()
{
    stopTimer();
    cancelPendingUpdate();
    for (auto* id : { ParameterIDs::keyOn, ParameterIDs::keyRoot, ParameterIDs::keyScale })
        apvts.removeParameterListener (id, this);
    state.removeListener (this);
    library.onChange = nullptr;
    renderPool.removeAllJobs (true, 10000);
}

juce::ValueTree ManiaSession::createDefaultState()
{
    juce::ValueTree s (SESSION);
    s.setProperty (nameId, newSessionName(), nullptr);
    s.setProperty (seedId, juce::String (juce::Random::getSystemRandom().nextInt64() ^ juce::Time::currentTimeMillis()), nullptr);
    s.appendChild (juce::ValueTree (PACKS), nullptr);

    juce::ValueTree lanes (LANES);
    for (int i = 0; i < numLanes; ++i)
    {
        juce::ValueTree l (LANE);
        l.setProperty (typeId, toString (defaultLaneTypes[i]), nullptr);
        l.setProperty (loopId, juce::String(), nullptr);
        l.setProperty (cropStartId, 0, nullptr);
        l.setProperty (cropLenId, 0, nullptr);
        l.setProperty (nudgeId, 0, nullptr);
        lanes.appendChild (l, nullptr);
    }
    s.appendChild (lanes, nullptr);
    return s;
}

juce::String ManiaSession::sessionName() const { return state.getProperty (nameId).toString(); }

//==============================================================================
LoopType ManiaSession::laneType (int i) const
{
    const auto t = loopTypeFromString (lane (i).getProperty (typeId).toString());
    return t == LoopType::None ? defaultLaneTypes[i] : t;
}

KeySettings ManiaSession::keySettings() const
{
    return { param (apvts, ParameterIDs::keyOn) > 0.5f,
             juce::roundToInt (param (apvts, ParameterIDs::keyRoot)),
             juce::roundToInt (param (apvts, ParameterIDs::keyScale)) == 0 };
}

bool ManiaSession::laneLocked (int i) const
{
    return param (apvts, ParameterIDs::lane (i, ParameterIDs::laneLock)) > 0.5f;
}

LaneControls ManiaSession::laneControls (int i, bool forExport) const
{
    namespace ID = ParameterIDs;
    LaneControls c;
    c.gainDb = param (apvts, ID::lane (i, ID::laneVol));
    c.pan = param (apvts, ID::lane (i, ID::lanePan));
    c.filter = param (apvts, ID::lane (i, ID::laneFilter));
    c.transients = juce::roundToInt (param (apvts, ID::transients));
    c.trim = param (apvts, ID::trim);
    c.audible = forExport || param (apvts, ID::lane (i, ID::laneMute)) < 0.5f;
    return c;
}

//==============================================================================
// Actions
void ManiaSession::spinAll()
{
    undoManager.beginNewTransaction ("Spin");
    const auto pool = library.getPool();
    const auto ks = keySettings();
    std::set<juce::String> pickedThisSpin;

    for (int i = 0; i < numLanes; ++i)
    {
        auto l = lane (i);
        const bool hasLoop = l.getProperty (loopId).toString().isNotEmpty();
        if (laneLocked (i) && hasLoop)
        {
            pickedThisSpin.insert (l.getProperty (loopId).toString());
            continue;   // LOCK protects a loop, never an empty lane
        }

        auto candidates = spinCandidates (pool, laneType (i), ks);
        if (candidates.empty())
        {
            l.setProperty (loopId, juce::String(), &undoManager);
            continue;
        }

        // Prefer something new: not the current loop, not a loop another lane just got (PERC 1 / PERC 2).
        std::vector<int> fresh;
        for (int c : candidates)
        {
            const auto& id = pool[(size_t) c].id;
            if (id != l.getProperty (loopId).toString() && pickedThisSpin.count (id) == 0)
                fresh.push_back (c);
        }
        const auto& from = fresh.empty() ? candidates : fresh;
        const auto& pick = pool[(size_t) from[(size_t) rng.nextInt ((int) from.size())]];

        pickedThisSpin.insert (pick.id);
        l.setProperty (loopId, pick.id, &undoManager);
        l.setProperty (cropStartId, 0, &undoManager);
        l.setProperty (cropLenId, pick.bars, &undoManager);
        l.setProperty (nudgeId, 0, &undoManager);
    }
    state.setProperty (seedId, juce::String (rng.nextInt64()), nullptr);
}

void ManiaSession::respin (int i)
{
    if (! juce::isPositiveAndBelow (i, numLanes))
        return;
    undoManager.beginNewTransaction ("Re-spin lane " + juce::String (i + 1));
    const auto pool = library.getPool();
    auto candidates = spinCandidates (pool, laneType (i), keySettings());
    auto l = lane (i);
    if (candidates.empty())
    {
        l.setProperty (loopId, juce::String(), &undoManager);
        return;
    }
    if (candidates.size() > 1)
        candidates.erase (std::remove_if (candidates.begin(), candidates.end(),
                                          [&] (int c) { return pool[(size_t) c].id == l.getProperty (loopId).toString(); }),
                          candidates.end());
    const auto& pick = pool[(size_t) candidates[(size_t) rng.nextInt ((int) candidates.size())]];
    l.setProperty (loopId, pick.id, &undoManager);
    l.setProperty (cropStartId, 0, &undoManager);
    l.setProperty (cropLenId, pick.bars, &undoManager);
    l.setProperty (nudgeId, 0, &undoManager);
}

void ManiaSession::setLaneType (int i, LoopType t)
{
    if (! juce::isPositiveAndBelow (i, numLanes) || t == LoopType::None || t == laneType (i))
        return;
    undoManager.beginNewTransaction ("Lane " + juce::String (i + 1) + " type");
    lane (i).setProperty (typeId, toString (t), &undoManager);
    // pick a loop of the new type in the same undo step
    const auto pool = library.getPool();
    const auto candidates = spinCandidates (pool, t, keySettings());
    auto l = lane (i);
    if (candidates.empty())
    {
        l.setProperty (loopId, juce::String(), &undoManager);
        return;
    }
    const auto& pick = pool[(size_t) candidates[(size_t) rng.nextInt ((int) candidates.size())]];
    l.setProperty (loopId, pick.id, &undoManager);
    l.setProperty (cropStartId, 0, &undoManager);
    l.setProperty (cropLenId, pick.bars, &undoManager);
    l.setProperty (nudgeId, 0, &undoManager);
}

void ManiaSession::setCrop (int i, int startBar, int lengthBars)
{
    if (! juce::isPositiveAndBelow (i, numLanes))
        return;
    auto l = lane (i);
    const int bars = views[(size_t) i].info ? views[(size_t) i].info->bars : 8;
    const int len = juce::jlimit (1, bars, lengthBars);
    const int start = juce::jlimit (0, bars - len, startBar);
    undoManager.beginNewTransaction ("Crop lane " + juce::String (i + 1));
    l.setProperty (cropLenId, len, &undoManager);
    l.setProperty (cropStartId, start, &undoManager);
}

void ManiaSession::setNudge (int i, int steps)
{
    if (! juce::isPositiveAndBelow (i, numLanes))
        return;
    undoManager.beginNewTransaction ("Nudge lane " + juce::String (i + 1));
    lane (i).setProperty (nudgeId, juce::jlimit (-15, 15, steps), &undoManager);
}

void ManiaSession::addPack (const juce::File& f)
{
    if (! f.isDirectory() && ! (f.existsAsFile() && f.hasFileExtension ("zip")))
        return;
    auto packs = state.getChildWithName (PACKS);
    for (const auto& p : packs)
        if (p.getProperty (pathId).toString() == f.getFullPathName())
            return;
    undoManager.beginNewTransaction ("Add pack");
    juce::ValueTree p (PACK);
    p.setProperty (pathId, f.getFullPathName(), nullptr);
    packs.appendChild (p, &undoManager);
    toasts.add ("Scanning <b>" + html (f.getFileName()) + "</b> ...");
}

void ManiaSession::newSession()
{
    undoManager.beginNewTransaction ("New session");
    state.getChildWithName (PACKS).removeAllChildren (&undoManager);
    for (int i = 0; i < numLanes; ++i)
    {
        lane (i).setProperty (loopId, juce::String(), &undoManager);
        lane (i).setProperty (typeId, toString (defaultLaneTypes[i]), &undoManager);
    }
    state.setProperty (nameId, newSessionName(), &undoManager);
}

//==============================================================================
// State
std::unique_ptr<juce::XmlElement> ManiaSession::createStateXml() const
{
    auto root = std::make_unique<juce::XmlElement> ("MANIA");
    root->setAttribute ("version", 1);
    if (auto params = apvts.copyState().createXml())
        root->addChildElement (params.release());
    if (auto s = state.createXml())
        root->addChildElement (s.release());
    return root;
}

void ManiaSession::restoreStateXml (const juce::XmlElement& xml)
{
    const juce::XmlElement* params = nullptr;
    const juce::XmlElement* sess = nullptr;

    if (xml.hasTagName ("MANIA"))
    {
        params = xml.getChildByName (apvts.state.getType());
        sess = xml.getChildByName (SESSION);
    }
    else if (xml.hasTagName (apvts.state.getType()))
    {
        params = &xml;   // older state: parameters only
    }

    if (params != nullptr)
        apvts.replaceState (juce::ValueTree::fromXml (*params));

    if (sess != nullptr)
    {
        auto restored = juce::ValueTree::fromXml (*sess);
        if (restored.isValid() && restored.getChildWithName (LANES).getNumChildren() == numLanes)
        {
            state.copyPropertiesAndChildrenFrom (restored, nullptr);
            if (! state.hasProperty (seedId))
                state.setProperty (seedId, juce::String (juce::Random::getSystemRandom().nextInt64()), nullptr);
            rng.setSeed (state.getProperty (seedId).toString().getLargeIntValue());
        }
    }

    undoManager.clearUndoHistory();
    syncPacksToLibrary();
    allDirty = true;
    triggerAsyncUpdate();
}

bool ManiaSession::saveSessionFile (const juce::File& f) const
{
    auto xml = createStateXml();
    return xml != nullptr && xml->writeTo (f);
}

bool ManiaSession::loadSessionFile (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("MANIA"))
        return false;
    restoreStateXml (*xml);
    return true;
}

//==============================================================================
// Rendering + publishing
void ManiaSession::setHostFormat (double bpm, double sampleRate)
{
    if (bpm > 0.0)        hostBpm.store (bpm);
    if (sampleRate > 0.0) hostSampleRate.store (sampleRate);
}

juce::String ManiaSession::renderKey (const LoopInfo& info, int semitones) const
{
    return info.id + "|" + juce::String (renderBpm, 3) + "|" + juce::String (renderSampleRate, 0) + "|" + juce::String (semitones);
}

void ManiaSession::refreshLane (int i)
{
    auto l = lane (i);
    auto& v = views[(size_t) i];
    const auto id = l.getProperty (loopId).toString();
    const auto type = laneType (i);

    v.info = id.isNotEmpty() ? library.findLoop (id) : std::nullopt;
    v.semitones = v.info ? keyShiftFor (*v.info, type, keySettings()) : 0;
    v.rendering = false;

    if (! v.info)
    {
        v.rendered = nullptr;
        publish (i, std::make_shared<LaneSnapshot>());
        changed();
        return;
    }

    if (renderSampleRate <= 0.0)
    {
        v.rendering = true;   // waiting for the host's sample rate / tempo
        changed();
        return;
    }

    const auto key = renderKey (*v.info, v.semitones);
    auto it = renderCache.find (key);
    if (it == renderCache.end())
    {
        v.rendering = true;
        requestRender (*v.info, v.semitones, key);
        changed();
        return;   // keep playing what's there until the render lands
    }

    v.rendered = it->second;
    auto snap = std::make_shared<LaneSnapshot>();
    snap->loop = it->second;
    const int bars = it->second->bars;
    int len = (int) l.getProperty (cropLenId);
    if (len <= 0 || len > bars) len = bars;
    snap->cropLen = len;
    snap->cropStart = juce::jlimit (0, bars - len, (int) l.getProperty (cropStartId));
    snap->nudge = juce::jlimit (-15, 15, (int) l.getProperty (nudgeId));
    snap->gateAllowed = ! neverGated (type);
    publish (i, snap);
    changed();
}

void ManiaSession::refreshAllLanes()
{
    for (int i = 0; i < numLanes; ++i)
        refreshLane (i);
}

void ManiaSession::requestRender (const LoopInfo& info, int semitones, const juce::String& key)
{
    if (inFlight.count (key) > 0)
        return;
    inFlight.insert (key);

    const double bpm = renderBpm, sr = renderSampleRate;
    renderPool.addJob ([info, semitones, key, bpm, sr, safe = juce::WeakReference<ManiaSession> (this)]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        auto rendered = renderLoop (info, bpm, sr, semitones, formats);

        juce::MessageManager::callAsync ([safe, key, rendered]
        {
            auto* self = safe.get();
            if (self == nullptr)
                return;
            self->inFlight.erase (key);
            if (rendered == nullptr)
            {
                self->toasts.add ("Couldn't read <b>" + html (LoopLibrary::displayName (key.upToFirstOccurrenceOf ("|", false, false))) + "</b>");
            }
            else
            {
                self->renderCache[key] = rendered;
                self->renderOrder.push_back (key);
                while (self->renderOrder.size() > maxCachedRenders)
                {
                    self->renderCache.erase (self->renderOrder.front());
                    self->renderOrder.erase (self->renderOrder.begin());
                }
            }
            for (int i = 0; i < numLanes; ++i)
                self->laneDirty[(size_t) i] = true;
            self->triggerAsyncUpdate();
        });
    });
}

void ManiaSession::publish (int i, LaneSnapshotPtr snap)
{
    published[(size_t) i] = snap;
    graveyard.push_back (snap);
    players[(size_t) i].publish (std::move (snap));
}

void ManiaSession::purgeGraveyard()
{
    // A snapshot only we still hold (use_count 1) is no longer referenced by the audio thread.
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [this] (const LaneSnapshotPtr& s)
                                     {
                                         for (auto& p : published)
                                             if (p == s) return false;
                                         return s.use_count() == 1;
                                     }),
                     graveyard.end());
}

bool ManiaSession::isRenderingIdle() const
{
    if (! inFlight.empty() || renderPool.getNumJobs() > 0)
        return false;
    for (auto& v : views)
        if (v.rendering)
            return false;
    return true;
}

void ManiaSession::syncPacksToLibrary()
{
    juce::StringArray paths;
    for (const auto& p : state.getChildWithName (PACKS))
        paths.add (p.getProperty (pathId).toString());
    library.setPacks (paths);
}

//==============================================================================
// Listeners
void ManiaSession::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier&)
{
    if (tree.hasType (LANE))
    {
        const int i = tree.getParent().indexOf (tree);
        if (juce::isPositiveAndBelow (i, numLanes))
            laneDirty[(size_t) i] = true;
    }
    changed();
    triggerAsyncUpdate();
}

void ManiaSession::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree&)
{
    if (parent.hasType (PACKS))
        syncPacksToLibrary();
    changed();
}

void ManiaSession::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree&, int)
{
    if (parent.hasType (PACKS))
    {
        syncPacksToLibrary();
        allDirty = true;
        triggerAsyncUpdate();
    }
    changed();
}

void ManiaSession::valueTreeRedirected (juce::ValueTree&)
{
    allDirty = true;
    triggerAsyncUpdate();
}

void ManiaSession::parameterChanged (const juce::String&, float)
{
    allDirty = true;   // KEY settings: may be called on the audio thread
    triggerAsyncUpdate();
}

void ManiaSession::handleAsyncUpdate()
{
    if (allDirty.exchange (false))
    {
        for (auto& d : laneDirty) d = false;
        refreshAllLanes();
        return;
    }
    for (int i = 0; i < numLanes; ++i)
        if (laneDirty[(size_t) i].exchange (false))
            refreshLane (i);
}

void ManiaSession::timerCallback()
{
    purgeGraveyard();

    // Follow the host's tempo / sample rate. Tempo changes are debounced (250 ms) so an automation
    // ramp doesn't trigger a render per block; the old renders keep playing in the meantime.
    const double sr = hostSampleRate.load(), bpm = hostBpm.load();
    if (sr <= 0.0)
        return;

    const auto now = juce::Time::getMillisecondCounter();
    const bool srChanged = std::abs (sr - renderSampleRate) > 0.5;
    if (std::abs (bpm - pendingBpm) > 1e-3)
    {
        pendingBpm = bpm;
        pendingSince = now;
    }
    const bool bpmSettled = std::abs (pendingBpm - renderBpm) > 1e-3 && now - pendingSince >= 250;

    if (srChanged || bpmSettled || renderBpm <= 0.0)
    {
        renderSampleRate = sr;
        renderBpm = pendingBpm > 0.0 ? pendingBpm : bpm;
        allDirty = true;
        handleAsyncUpdate();
    }
}

//==============================================================================
// Export
juce::File ManiaSession::getExportFolder() const
{
    const auto name = juce::File::createLegalFileName (sessionName());
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
        .getChildFile ("Mania").getChildFile ("Exports").getChildFile (name.isEmpty() ? "Session" : name);
}

juce::Array<juce::File> ManiaSession::exportLanes (const juce::Array<int>& lanesToExport, bool skipSilent)
{
    juce::Array<juce::File> files;
    const auto folder = getExportFolder();
    if (! folder.createDirectory())
        return files;

    bool anySolo = false;
    for (int i = 0; i < numLanes; ++i)
        anySolo = anySolo || param (apvts, ParameterIDs::lane (i, ParameterIDs::laneSolo)) > 0.5f;

    for (int i : lanesToExport)
    {
        if (! juce::isPositiveAndBelow (i, numLanes))
            continue;
        const auto snap = published[(size_t) i];
        const auto& v = views[(size_t) i];
        if (snap == nullptr || snap->loop == nullptr || ! v.info)
            continue;
        if (skipSilent)
        {
            const bool muted = param (apvts, ParameterIDs::lane (i, ParameterIDs::laneMute)) > 0.5f;
            const bool solo = param (apvts, ParameterIDs::lane (i, ParameterIDs::laneSolo)) > 0.5f;
            if (muted || (anySolo && ! solo))
                continue;
        }

        const auto c = laneControls (i, true);
        const auto descriptor = v.info->id + "|" + juce::String (snap->cropStart) + "|" + juce::String (snap->cropLen)
                              + "|" + juce::String (snap->nudge) + "|" + juce::String (snap->loop->bpm, 3)
                              + "|" + juce::String (snap->loop->sampleRate, 0) + "|" + juce::String (snap->loop->semitones)
                              + "|" + juce::String (c.gainDb, 1) + "|" + juce::String (c.pan, 2) + "|" + juce::String (c.filter, 3)
                              + "|" + juce::String (snap->gateAllowed ? c.transients : 0) + "|" + juce::String (c.trim, 1);
        const auto hash = juce::String::toHexString (descriptor.hashCode64()).getLastCharacters (6);

        KeyInfo key = v.info->key;
        if (key.isValid())
            key.pitchClass = ((key.pitchClass + snap->loop->semitones) % 12 + 12) % 12;
        const auto fileName = juce::File::createLegalFileName (
            juce::String (toString (laneType (i))) + "_" + juce::String (juce::roundToInt (snap->loop->bpm))
            + (key.isValid() ? "_" + key.toString() : juce::String()) + "_" + hash + ".wav");
        const auto file = folder.getChildFile (fileName);

        if (! file.existsAsFile())
        {
            auto audio = LanePlayer::renderOffline (*snap, c);
            juce::WavAudioFormat wav;
            auto tmp = file.getSiblingFile (file.getFileName() + ".part");
            std::unique_ptr<juce::OutputStream> os (tmp.createOutputStream().release());
            if (os == nullptr)
                continue;
            auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                       .withSampleRate (snap->loop->sampleRate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()))
                continue;
            writer.reset();
            if (! tmp.moveFileTo (file))
                continue;
        }
        files.add (file);
    }
    return files;
}

juce::File ManiaSession::getLoopFile (int i) const
{
    if (! juce::isPositiveAndBelow (i, numLanes) || ! views[(size_t) i].info)
        return {};
    const auto& id = views[(size_t) i].info->id;
    return juce::File (id.contains ("::") ? id.upToFirstOccurrenceOf ("::", false, false) : id);
}

//==============================================================================
// UI model
juce::var ManiaSession::getLanesJson() const
{
    juce::Array<juce::var> lanes;
    for (int i = 0; i < numLanes; ++i)
    {
        const auto l = lane (i);
        const auto& v = views[(size_t) i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("type", juce::String (toString (laneType (i))));
        o->setProperty ("rendering", v.rendering);
        o->setProperty ("missing", ! v.info && l.getProperty (loopId).toString().isNotEmpty() && ! library.isScanning());

        if (v.info)
        {
            const auto& info = *v.info;
            auto* loop = new juce::DynamicObject();
            loop->setProperty ("name", info.fileName);
            const auto zip = info.isZipEntry();
            loop->setProperty ("path", zip ? juce::File (info.id.upToFirstOccurrenceOf ("::", false, false)).getFileName()
                                                 + " / " + info.id.fromFirstOccurrenceOf ("::", false, false)
                                           : info.id);
            loop->setProperty ("bpm", juce::roundToInt (info.bpm));
            loop->setProperty ("bars", info.bars);
            loop->setProperty ("keyText", info.key.toString());
            KeyInfo shifted = info.key;
            if (shifted.isValid() && v.semitones != 0)
                shifted.pitchClass = ((shifted.pitchClass + v.semitones) % 12 + 12) % 12;
            loop->setProperty ("retuneText", v.semitones != 0 ? shifted.toString() : juce::String());
            if (v.rendered != nullptr)
            {
                juce::Array<juce::var> peaks;
                for (float p : v.rendered->peaks)
                    peaks.add (std::round (p * 1000.0f) / 1000.0f);
                loop->setProperty ("peaks", peaks);
                loop->setProperty ("rev", juce::String::toHexString ((juce::int64) (juce::pointer_sized_int) v.rendered.get()));
            }
            o->setProperty ("loop", juce::var (loop));
        }
        else
        {
            o->setProperty ("loop", juce::var());
        }

        const int bars = v.info ? v.info->bars : 0;
        int len = (int) l.getProperty (cropLenId);
        if (len <= 0 || len > bars) len = bars;
        o->setProperty ("cropStart", juce::jlimit (0, juce::jmax (0, bars - len), (int) l.getProperty (cropStartId)));
        o->setProperty ("cropLen", len);
        o->setProperty ("nudge", (int) l.getProperty (nudgeId));
        lanes.add (juce::var (o));
    }
    return lanes;
}

juce::var ManiaSession::getSessionJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("packs", library.getNumPacks());
    o->setProperty ("loops", (int) library.getPool().size());
    o->setProperty ("status", library.getStatus());
    o->setProperty ("scanning", library.isScanning());
    o->setProperty ("name", sessionName());
    return juce::var (o);
}

juce::String ManiaSession::takeToast()
{
    if (toasts.isEmpty())
        return {};
    auto t = toasts[0];
    toasts.remove (0);
    return t;
}
}
