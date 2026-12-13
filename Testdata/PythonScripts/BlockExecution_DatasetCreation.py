#@ Port : {"type": "in", "name": "DataInput", "label" : "Data Input"}
#@ Port : {"type": "out", "name": "DataOutput", "label" : " Data Output"}
import OpenTwin 
import json

def __main__(this):
    portData = OpenTwin.GetPortData("DataInput")
    portDatasetInfos = OpenTwin.GetDatasetInfosForPort("DataInput")
    print(portDatasetInfos)
    
    portDataObjects = json.loads(portData)
    newSeriesName= "NegativeSeries"
    for data in portDataObjects:
        data["Values"] = -int(data["Values"])
        data["Series"] = newSeriesName
    OpenTwin.CreateCurveDataset(json.dumps(portDataObjects),portDatasetInfos[0],newSeriesName,"DataOutput")
    
    
    
