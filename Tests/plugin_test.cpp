#include "../Source/Plugin.cpp"
#include <cstdio>
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    int fails = 0; juce::Random rnd (1);
    for (double sr : { 44100.0, 48000.0, 192000.0 })
        for (int ch : { 1, 2 })
            for (int block : { 1, 64, 2048 })
                for (int mode = 0; mode < 3; ++mode) // 0 varsayilan, 1 her sey maks, 2 her sey min
                {
                    SertVokal p;
                    p.setPlayConfigDetails (ch, ch, sr, block);
                    for (auto* prm : p.getParameters()) if (mode) prm->setValueNotifyingHost (mode == 1 ? 1.0f : 0.0f);
                    p.prepareToPlay (sr, block);
                    juce::AudioBuffer<float> b (ch, block); juce::MidiBuffer m;
                    float peak = 0; bool finite = true;
                    for (int done = 0; done < (int) sr / 2; done += block)
                    {
                        for (int c = 0; c < ch; ++c)
                            for (int i = 0; i < block; ++i)
                                b.setSample (c, i, (float) std::sin ((done + i) * 2 * M_PI * 177 / sr) + rnd.nextFloat() - 0.5f);
                        p.processBlock (b, m);
                        for (int c = 0; c < ch; ++c)
                            for (int i = 0; i < block; ++i)
                            { const float v = b.getSample (c, i); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
                    }
                    if (! finite || peak > 0.967f || peak < 0.001f) { ++fails; printf ("HATA sr %g ch %d blok %d mod %d tepe %f\n", sr, ch, block, mode, peak); }
                }
    printf ("54 ayar kombinasyonu, hata: %d\n", fails);
    SertVokal p;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    juce::File f ("/tmp/ui.png"); f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), os);
    return fails;
}
