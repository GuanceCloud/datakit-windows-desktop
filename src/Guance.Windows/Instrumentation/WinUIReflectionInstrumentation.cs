using System.Reflection;
using System.Runtime.CompilerServices;

namespace Guance.Windows;

internal sealed class WinUIReflectionInstrumentation
{
    private static readonly ConditionalWeakTable<object, WinUIReflectionInstrumentation> WindowAttachments = new();
    [ThreadStatic]
    private static bool KeyboardInputActive;

    private readonly WeakReference<GuanceClient> owner;
    private readonly SynchronizationContext? uiContext = SynchronizationContext.Current;
    private readonly int uiThread = Environment.CurrentManagedThreadId;
    // A subscription references its target. Weak keys let removed controls leave the tree independently.
    private readonly ConditionalWeakTable<object, List<ReflectionEventSubscription>> subscriptions = new();
    private ReflectionEventSubscription? rendering;
    private int detached;

    private WinUIReflectionInstrumentation(GuanceClient client)
    {
        owner = new WeakReference<GuanceClient>(client);
    }

    public static void Attach(GuanceClient client, object window, string? viewName)
    {
        if (WindowAttachments.TryGetValue(window, out var previous))
        {
            if (previous.TryGetActiveClient(out var active) && ReferenceEquals(active, client))
            {
                previous.AttachContentTree(window);
                return;
            }
            previous.DetachWindow(window);
        }

        var attachment = new WinUIReflectionInstrumentation(client);
        WindowAttachments.Add(window, attachment);
        client.MarkApplicationWindowCreated();
        attachment.AttachWindow(window, string.IsNullOrWhiteSpace(viewName) ? ReadTitle(window) ?? window.GetType().Name : viewName);
    }

    private void AttachWindow(object window, string name)
    {
        var started = 0;
        AddEventHandler(window, "Activated", (_, args) =>
        {
            if (!TryGetActiveClient(out var active)) return;
            var activationState = args is null
                ? null
                : ReadProperty(args, "WindowActivationState")?.ToString();
            if (string.Equals(activationState, "Deactivated", StringComparison.OrdinalIgnoreCase))
            {
                PostToUi(client =>
                {
                    if (!WindowsApplicationActivation.IsCurrentProcessForeground())
                    {
                        client.NotifyApplicationBackgrounded();
                    }
                });
                return;
            }

            active.NotifyApplicationForegrounding();
            if (Interlocked.Exchange(ref started, 1) == 0)
            {
                active.StartView(name);
                active.CaptureSessionReplayFullSnapshot(window);
                AttachContentTree(window);
            }

            QueueFrameCompletion(window);
        });
        AddEventHandler(window, "SizeChanged", (_, _) =>
        {
            if (!TryGetActiveClient(out var active)) return;
            var (width, height) = ReadSize(window);
            active.CaptureSessionReplayResize(name, width, height);
            AttachContentTree(window);
        });
        AddEventHandler(window, "Closed", (_, _) =>
        {
            DetachWindow(window);
            if (owner.TryGetTarget(out var active)) active.StopView();
        });
        AttachContentTree(window);
    }

    private void PostToUi(Action<GuanceClient> action)
    {
        void Invoke(object? _)
        {
            if (TryGetActiveClient(out var active)) action(active);
        }

        if (uiContext is null) Invoke(null);
        else uiContext.Post(Invoke, null);
    }

    private void QueueFrameCompletion(object window)
    {
        if (rendering is not null) return;
        var compositionTarget = window.GetType().Assembly.GetType("Microsoft.UI.Xaml.Media.CompositionTarget");
        if (compositionTarget is not null)
        {
            rendering = ReflectionEventSubscription.TryCreateStatic(compositionTarget, "Rendering", (_, _) =>
            {
                rendering?.Dispose();
                rendering = null;
                if (TryGetActiveClient(out var active)) active.NotifyApplicationFrameRendered();
            });
            if (rendering is not null) return;
        }

        PostToUi(client => client.NotifyApplicationFrameRendered());
    }

    internal static void Detach(GuanceClient client)
    {
        foreach (var entry in WindowAttachments)
        {
            var attachment = entry.Value;
            if (attachment.owner.TryGetTarget(out var active) && ReferenceEquals(active, client))
            {
                attachment.DetachWindow(entry.Key);
            }
        }
    }

    private void DetachWindow(object window)
    {
        lock (WindowAttachments)
        {
            if (Interlocked.Exchange(ref detached, 1) != 0) return;
            WindowAttachments.Remove(window);
        }
        if (uiContext is not null && uiThread != Environment.CurrentManagedThreadId)
        {
            uiContext.Post(_ => Unsubscribe(), null);
            return;
        }
        Unsubscribe();
    }

    private void Unsubscribe()
    {
        rendering?.Dispose();
        rendering = null;
        foreach (var entry in subscriptions)
        {
            foreach (var subscription in entry.Value) subscription.Dispose();
        }
        subscriptions.Clear();
    }

    private bool TryGetActiveClient(out GuanceClient client)
    {
        client = null!;
        return Volatile.Read(ref detached) == 0 && owner.TryGetTarget(out client!);
    }

    private static string? ReadTitle(object window)
    {
        return window.GetType().GetRuntimeProperty("Title")?.GetValue(window) as string;
    }

    private void AttachContentTree(object window)
    {
        var content = window.GetType().GetRuntimeProperty("Content")?.GetValue(window);
        if (content is not null)
        {
            AttachElementTree(content, new HashSet<object>());
        }
    }

    private void AttachElementTree(object element, ISet<object> visited)
    {
        if (!visited.Add(element))
        {
            return;
        }

        AttachElement(element);
        foreach (var child in EnumerateChildren(element))
        {
            AttachElementTree(child, visited);
        }
    }

    private void AttachElement(object element)
    {
        if (subscriptions.TryGetValue(element, out _))
        {
            return;
        }

        subscriptions.Add(element, new());
        AddEventHandler(element, "PointerPressed", (_, _) => KeyboardInputActive = false);
        AddEventHandler(element, "KeyDown", (_, _) => KeyboardInputActive = true);
        AddEventHandler(element, "KeyUp", (_, _) => QueueKeyboardInputReset());
        if (IsWebViewCandidate(element) && TryGetActiveClient(out var client))
        {
            client.AttachDiscoveredWebView(element);
        }
        AddEventHandler(element, "Loaded", (_, _) =>
        {
            if (IsWebViewCandidate(element) && TryGetActiveClient(out var active))
            {
                active.AttachDiscoveredWebView(element);
            }
            AttachElementTree(element, new HashSet<object>());
        });

        if (HasTypeName(element, "ButtonBase", "Button", "HyperlinkButton", "AppBarButton", "AppBarToggleButton", "CommandBarFlyoutCommandBar"))
        {
            AddEventHandler(element, "Click", (_, _) => TrackWinUIAction(element, "click"));
        }

        if (HasTypeName(element, "MenuFlyoutItem", "ToggleMenuFlyoutItem", "NavigationViewItem", "TreeViewItem"))
        {
            AddEventHandler(element, "Click", (_, _) => TrackWinUIAction(element, "menu"));
            AddEventHandler(element, "Invoked", (_, _) => TrackWinUIAction(element, "menu"));
        }

        if (HasTypeName(element, "TextBox", "RichEditBox"))
        {
            AddEventHandler(element, "GotFocus", (_, _) => TrackWinUIInputFocus(element));
            AddEventHandler(element, "TextChanged", (_, _) => CaptureWinUIInputChange(element));
        }

        if (HasTypeName(element, "PasswordBox"))
        {
            AddEventHandler(element, "GotFocus", (_, _) => TrackWinUIInputFocus(element));
            AddEventHandler(element, "PasswordChanged", (_, _) => CaptureWinUIInputChange(element));
        }

        if (HasTypeName(element, "Selector", "ComboBox", "ListBox", "ListViewBase", "ListView", "GridView", "NavigationView", "TreeView"))
        {
            AddEventHandler(element, "SelectionChanged", (_, _) => TrackWinUIAction(element, "selection"));
            AddEventHandler(element, "SelectionChanged", (_, _) => AttachElementTree(element, new HashSet<object>()));
            AddEventHandler(element, "ItemInvoked", (_, _) => TrackWinUIAction(element, "selection"));
        }

        if (HasTypeName(element, "ToggleButton", "CheckBox", "RadioButton", "AppBarToggleButton"))
        {
            AddEventHandler(element, "Checked", (_, _) => TrackWinUIAction(element, "toggle"));
            AddEventHandler(element, "Unchecked", (_, _) => TrackWinUIAction(element, "toggle"));
        }

        if (HasTypeName(element, "ToggleSwitch"))
        {
            AddEventHandler(element, "Toggled", (_, _) => TrackWinUIAction(element, "toggle"));
        }
    }

    private static IEnumerable<object> EnumerateChildren(object element)
    {
        foreach (var propertyName in new[] { "Content", "Child", "Header", "Footer", "PaneHeader", "PaneFooter", "TemplateRoot", "ContentTemplateRoot" })
        {
            var value = ReadProperty(element, propertyName);
            if (IsWinUICandidate(value))
            {
                yield return value!;
            }
        }

        foreach (var propertyName in new[] { "Children", "Items", "MenuItems", "PrimaryCommands", "SecondaryCommands", "FooterMenuItems" })
        {
            if (ReadProperty(element, propertyName) is not System.Collections.IEnumerable items)
            {
                continue;
            }

            foreach (var item in items)
            {
                if (IsWinUICandidate(item))
                {
                    yield return item!;
                }
            }
        }
    }

    private void TrackWinUIAction(
        object element,
        string replayInteractionType,
        bool replayAsInput = false)
    {
        if (!TryGetActiveClient(out var client))
        {
            return;
        }
        var name = ElementName(element);
        client.StartAction(
            name,
            KeyboardInputActive ? RumConstants.ActionTypeKey : RumConstants.ActionTypeClick);
        if (replayAsInput)
        {
            client.CaptureSessionReplayInput(name);
            return;
        }

        client.CaptureSessionReplayInteraction(replayInteractionType, name);
    }

    private static void QueueKeyboardInputReset()
    {
        var context = SynchronizationContext.Current;
        if (context is null)
        {
            KeyboardInputActive = false;
            return;
        }

        context.Post(_ => KeyboardInputActive = false, null);
    }

    private void TrackWinUIInputFocus(object element)
    {
        if (CanTrackWinUIInput(element))
        {
            TrackWinUIAction(element, "input", replayAsInput: true);
        }
    }

    private void CaptureWinUIInputChange(object element)
    {
        if (!CanTrackWinUIInput(element) || !IsWinUIInputFocused(element) || !TryGetActiveClient(out var client))
        {
            return;
        }

        client.CaptureSessionReplayInput(ElementName(element));
    }

    private static bool CanTrackWinUIInput(object element)
    {
        return ReadProperty(element, "IsEnabled") is not bool enabled || enabled
            ? ReadProperty(element, "IsReadOnly") is not bool readOnly || !readOnly
            : false;
    }

    private static bool IsWinUIInputFocused(object element)
    {
        var focusState = ReadProperty(element, "FocusState")?.ToString();
        return !string.IsNullOrWhiteSpace(focusState) && !string.Equals(focusState, "Unfocused", StringComparison.OrdinalIgnoreCase);
    }

    private static string ElementName(object element)
    {
        // Input values must never become telemetry identifiers, even when replay is off.
        // Check the full type hierarchy so custom subclasses (including PasswordBox) stay protected.
        if (HasTypeName(element, "TextBox", "RichEditBox", "PasswordBox", "ComboBox",
            "AutoSuggestBox", "NumberBox", "DatePicker", "TimePicker", "CalendarDatePicker"))
        {
            return ReadString(element, "Name") ?? element.GetType().Name;
        }

        return ReadString(element, "Name") ??
               ReadString(element, "Text") ??
               ReadString(element, "Header") ??
               ReadString(element, "PlaceholderText") ??
               ReadContentString(element) ??
               element.GetType().Name;
    }

    private static string? ReadContentString(object element)
    {
        var content = ReadProperty(element, "Content");
        return content is string text && !string.IsNullOrWhiteSpace(text) ? text : null;
    }

    private static string? ReadString(object target, string propertyName)
    {
        var value = ReadProperty(target, propertyName);
        return value is string text && !string.IsNullOrWhiteSpace(text) ? text : null;
    }

    private static object? ReadProperty(object target, string propertyName)
    {
        return target.GetType().GetRuntimeProperty(propertyName)?.GetValue(target);
    }

    private static bool IsWinUICandidate(object? value)
    {
        if (value is null || value is string)
        {
            return false;
        }

        var type = value.GetType();
        if (type.GetRuntimeProperty("CoreWebView2") is not null)
        {
            return true;
        }
        while (type is not null)
        {
            if (type.Namespace?.StartsWith("Microsoft.UI.Xaml", StringComparison.Ordinal) == true)
            {
                return true;
            }

            type = type.BaseType;
        }

        return false;
    }

    private static bool IsWebViewCandidate(object element)
    {
        return element.GetType().GetRuntimeProperty("CoreWebView2") is not null;
    }

    private static bool HasTypeName(object target, params string[] typeNames)
    {
        var type = target.GetType();
        while (type is not null)
        {
            if (typeNames.Contains(type.Name, StringComparer.Ordinal))
            {
                return true;
            }

            type = type.BaseType;
        }

        return false;
    }

    private static (double Width, double Height) ReadSize(object window)
    {
        var content = window.GetType().GetRuntimeProperty("Content")?.GetValue(window);
        var width = ReadDouble(content, "ActualWidth") ?? ReadDouble(window, "Width") ?? ReadDouble(window, "Bounds.Width") ?? 0;
        var height = ReadDouble(content, "ActualHeight") ?? ReadDouble(window, "Height") ?? ReadDouble(window, "Bounds.Height") ?? 0;
        return (width, height);
    }

    private static double? ReadDouble(object? target, string propertyPath)
    {
        if (target is null)
        {
            return null;
        }

        object? current = target;
        foreach (var part in propertyPath.Split('.'))
        {
            current = current?.GetType().GetRuntimeProperty(part)?.GetValue(current);
            if (current is null)
            {
                return null;
            }
        }

        return current switch
        {
            double d => d,
            float f => f,
            int i => i,
            decimal m => (double)m,
            _ => null
        };
    }

    private void AddEventHandler(object target, string eventName, Action<object?, object?> action)
    {
        var subscription = ReflectionEventSubscription.TryCreate(target, eventName, (sender, args) =>
        {
            if (Volatile.Read(ref detached) == 0) action(sender, args);
        });
        if (subscription is not null)
        {
            subscriptions.GetOrCreateValue(target).Add(subscription);
        }
    }
}
