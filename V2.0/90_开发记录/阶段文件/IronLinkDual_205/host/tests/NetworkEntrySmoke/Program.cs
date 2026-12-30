using IndustrialFieldDataAcquisitionTerminal;
using System.Reflection;

using var field = new NetworkConfigTextBox { Text = "192.168.1.20" };
var command = typeof(NetworkConfigTextBox).GetMethod("ProcessCmdKey", BindingFlags.NonPublic | BindingFlags.Instance)!;
object[] arguments = { Message.Create(IntPtr.Zero, 0x100, (IntPtr)Keys.Enter, IntPtr.Zero), Keys.Enter };
if (!(bool)command.Invoke(field, arguments)!) throw new Exception("Enter must not activate the dialog's read or save button.");
if (field.Text != "192.168.1.20") throw new Exception("Edited address must remain unchanged.");
Console.WriteLine("Network entry Enter handling passed.");
