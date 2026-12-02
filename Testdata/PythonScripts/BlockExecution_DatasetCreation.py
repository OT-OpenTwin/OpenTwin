#@ Port : {"type": "in", "name": "DataInput", "label" : "Data Input"}
#@ Port : {"type": "out", "name": "DataOutput", "label" : " Data Output"}
import OpenTwin 
import json

def __main__(this):
    portData = OpenTwin.GetPortData("DataInput")
    portDatasetInfos = OpenTwin.GetDatasetInfosForPort("DataInput")
    print(portDatasetInfos)
    
    #portDataObjects = json.loads(portData)
    #for data in portDataObjects:
    #    data["Values"] = -int(data["Values"])
    
    #OpenTwin.CreateCurveDataset(json.dumps(portDataObjects),portDatasetInfos,"NewSeries","DataOutput")
    
    
    
