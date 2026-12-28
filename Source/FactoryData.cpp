#include "Samples.h"
#include <BinaryData.h>

const void* tw::factoryData (const juce::String& id, int& size)
{
    return BinaryData::getNamedResource ((id + "_twpk").toRawUTF8(), size);
}
