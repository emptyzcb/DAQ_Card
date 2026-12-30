using System.Reflection;

internal static class Program
{
    [STAThread]
    private static void Main()
    {
        var folder=Path.Combine(Path.GetTempPath(),"daq-endpoint-"+Guid.NewGuid().ToString("N"));
        try {
            var asm=Assembly.Load("IndustrialFieldDataAcquisitionTerminal");
            var formType=asm.GetType("IndustrialFieldDataAcquisitionTerminal.MainForm",true)!;
            var catalogType=asm.GetType("IndustrialFieldDataAcquisitionTerminal.DeviceCatalog",true)!;
            var profileType=asm.GetType("IndustrialFieldDataAcquisitionTerminal.DeviceProfile",true)!;
            var catalog=Activator.CreateInstance(catalogType,Path.Combine(folder,"devices.json"))!;
            var load=catalogType.GetMethod("Load")!; var save=catalogType.GetMethod("Save")!;
            var id=Guid.NewGuid(); var otherId=Guid.NewGuid();
            object Profile(Guid i,string name,string ip) => Activator.CreateInstance(profileType,i,name,"DAQ-800",ip,5000,(byte)1,250,"备注")!;
            var profiles=Array.CreateInstance(profileType,2); profiles.SetValue(Profile(id,"设备 A","192.168.1.10"),0);
            var other=Profile(otherId,"设备 B","192.168.1.30"); profiles.SetValue(other,1);
            var snapshot=save.Invoke(catalog,new object[]{profiles,"missing"})!;
            using var form=(Form)Activator.CreateInstance(formType,nonPublic:true)!;
            const BindingFlags flags=BindingFlags.NonPublic|BindingFlags.Instance;
            formType.GetField("deviceCatalog",flags)!.SetValue(form,catalog);
            formType.GetField("deviceSnapshot",flags)!.SetValue(form,snapshot);
            formType.GetField("selectedDeviceId",flags)!.SetValue(form,id);
            var sync=formType.GetMethod("SyncDeviceEndpointAfterBoardChange",flags)!;
            if (!(bool)sync.Invoke(form,new object[]{id,"192.168.1.20",6000})!) throw new Exception("active endpoint did not save");
            var reloaded=load.Invoke(catalog,null)!;
            var items=((System.Collections.IEnumerable)reloaded.GetType().GetProperty("Devices")!.GetValue(reloaded)!).Cast<object>().ToArray();
            var savedHost=profileType.GetProperty("Host")!.GetValue(items[0]) as string;
            if (savedHost!="192.168.1.20" ||
                (int)profileType.GetProperty("Port")!.GetValue(items[0])! != 6000 || !items[1].Equals(other))
                throw new Exception("endpoint persistence or unrelated device preservation failed");
            if ((bool)sync.Invoke(form,new object[]{otherId,"192.168.1.99",5000})!) throw new Exception("inactive device must not be changed");
            var sensorsField=formType.GetField("workbenchSensors",flags)!;
            sensorsField.SetValue(form,Activator.CreateInstance(sensorsField.FieldType)!);
            if (!(bool)sync.Invoke(form,new object[]{id,"192.168.1.21",6000})!) throw new Exception("project endpoint did not update");
            if (!(bool)formType.GetField("workbenchDirty",flags)!.GetValue(form)!) throw new Exception("project must be marked unsaved");
            var projectSnapshot=formType.GetField("deviceSnapshot",flags)!.GetValue(form)!;
            var projectItems=((System.Collections.IEnumerable)projectSnapshot.GetType().GetProperty("Devices")!.GetValue(projectSnapshot)!).Cast<object>().ToArray();
            if ((profileType.GetProperty("Host")!.GetValue(projectItems[0]) as string)!="192.168.1.21" || !projectItems[1].Equals(other))
                throw new Exception("project endpoint or other device incorrect");
            var diskSnapshot=load.Invoke(catalog,null)!;
            var diskItems=((System.Collections.IEnumerable)diskSnapshot.GetType().GetProperty("Devices")!.GetValue(diskSnapshot)!).Cast<object>().ToArray();
            if ((profileType.GetProperty("Host")!.GetValue(diskItems[0]) as string)!="192.168.1.20")
                throw new Exception("project edits must not change the local catalog");
            Console.WriteLine("Active device endpoint persisted; unrelated device stayed unchanged.");
        } finally { if (Directory.Exists(folder)) Directory.Delete(folder,recursive:true); }
    }
}
