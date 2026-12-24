namespace Microsoft.UI.Xaml.Controls;

internal class ButtonBase
{
    public string? Name { get; init; }

    public event EventHandler? Click;

    public int ClickSubscriberCount => Click?.GetInvocationList().Length ?? 0;

    public event EventHandler? KeyDown;

    public event EventHandler? KeyUp;

    public event EventHandler? PointerPressed;

    public void RaiseClick() => Click?.Invoke(this, EventArgs.Empty);

    public void RaiseKeyDown() => KeyDown?.Invoke(this, EventArgs.Empty);

    public void RaiseKeyUp() => KeyUp?.Invoke(this, EventArgs.Empty);

    public void RaisePointerPressed() => PointerPressed?.Invoke(this, EventArgs.Empty);
}

internal sealed class Button : ButtonBase;

internal class TextBox
{
    public string? Name { get; init; }
    public string? Text { get; init; }
    public event EventHandler? GotFocus;
    public void RaiseGotFocus() => GotFocus?.Invoke(this, EventArgs.Empty);
}

internal sealed class PasswordBox : TextBox;
internal sealed class ComboBox : TextBox
{
    public event EventHandler? SelectionChanged;
    public void RaiseSelectionChanged() => SelectionChanged?.Invoke(this, EventArgs.Empty);
}
