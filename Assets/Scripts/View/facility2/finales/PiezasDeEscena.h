#pragma once

#include "Engine/Scene/GameObject.h"

#include <string>

namespace anomaly::escena
{

inline strace::GameObject* Child(strace::GameObject* parent, const std::string& name)
{
    if (!parent)
    {
        return nullptr;
    }

    for (const auto& child : parent->children)
    {
        if (child && child->name == name)
        {
            return child.get();
        }
    }

    return nullptr;
}

inline void Show(strace::GameObject* node, bool visible)
{
    if (node && node->active != visible)
    {
        node->active = visible;
    }
}

}