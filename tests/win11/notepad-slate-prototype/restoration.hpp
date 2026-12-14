#pragma once
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Data.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>

namespace SlateRestore {
namespace X = winrt::Microsoft::UI::Xaml;
using Value = winrt::Windows::Foundation::IInspectable;

// A BindingExpression is not a value accepted by SetValue. Preserve the Binding
// definition instead. TemplateBinding is not exposed by GetBindingExpression:
// overriding it destroys it, and ClearValue does not put it back. Refuse those
// ambiguous properties; their owning control or state brush must be styled.
struct Surface {
    X::DependencyObject element{nullptr};
    X::DependencyProperty property{nullptr};
    Value local{nullptr}, applied{nullptr};
    X::Data::Binding binding{nullptr};
    bool unset=false, changed=false;

    bool capture(X::DependencyObject const& object, X::DependencyProperty const& dp,
                 bool explicitLocalNull=false, bool opaqueExpression=false) {
        element=object; property=dp;
        if(auto fe=object.try_as<X::FrameworkElement>())
            if(auto expression=fe.GetBindingExpression(dp)) binding=expression.ParentBinding();
        local=object.ReadLocalValue(dp);
        unset=local==X::DependencyProperty::UnsetValue() || (!local && !explicitLocalNull);
        if(binding) return true;
        if(opaqueExpression) return false;
        auto effective=object.GetValue(dp);
        // WinUI reports null for a TemplateBinding local value, although the
        // effective value is a brush. Do not destroy that hidden expression.
        if(!local && effective) return false;
        if(local && !unset && !local.try_as<X::Media::Brush>()) return false;
        return true;
    }
    void apply(Value const& value) { element.SetValue(property,value); applied=value; changed=true; }
    void restore() {
        if(!changed) return;
        // Respect a new binding/value installed by the application meanwhile.
        if(element.ReadLocalValue(property)==applied) {
            if(binding) element.as<X::FrameworkElement>().SetBinding(property,binding);
            else if(unset) element.ClearValue(property);
            else element.SetValue(property,local);
        }
        changed=false;
    }
};

// An active visual state can retain the replacement brush after Setter.Value
// is restored. Revert that brush too, without forcing the native control through
// unrelated states. Never mutate the application's original/shared brush.
struct StateBrush {
    Value original{nullptr};
    X::Media::SolidColorBrush replacement{nullptr};
    winrt::Windows::UI::Color color{};
    double opacity=1;
    bool capture(Value const& value, winrt::Windows::UI::Color const& slate) {
        auto brush=value.try_as<X::Media::SolidColorBrush>();
        if(!brush) return false;
        original=value; color=brush.Color(); opacity=brush.Opacity();
        replacement=X::Media::SolidColorBrush(slate); replacement.Opacity(opacity);
        return true;
    }
    void restorePaint() { if(replacement) { replacement.Color(color); replacement.Opacity(opacity); } }
};
}
