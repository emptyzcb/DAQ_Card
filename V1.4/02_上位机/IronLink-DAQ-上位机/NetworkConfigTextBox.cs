namespace IndustrialFieldDataAcquisitionTerminal;

// Enter in a network field must not activate whichever dialog button was last focused.
internal sealed class NetworkConfigTextBox : TextBox
{
    protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
    {
        if (keyData == Keys.Enter) return true;
        return base.ProcessCmdKey(ref msg, keyData);
    }
}
